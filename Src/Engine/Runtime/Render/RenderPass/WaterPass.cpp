#include <Runtime/Render/RenderPass/WaterPass.h>

#include <Runtime/Core/Math/BoundingVolumes.h>
#include <Runtime/Core/Profiler/Profiler.h>

#include "Runtime/Utilities/Time.h"
#include <Runtime/Graphics/Base/GPULimits.h>
#include <Runtime/Graphics/Base/GPUPipelineState.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/RenderTargetPool.h>
#include <Runtime/Graphics/Shaders/GPUConstantBuffer.h>
#include <Runtime/Graphics/Shaders/ShaderProgramInstance.h>
#include <Runtime/Graphics/Textures/GPUTexture.h>
#include <Runtime/Level/Actors/WaterSimulation.h>
#include <Runtime/Render/RenderBuffers.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RenderFeatures/ExponentialHeightFogRender.h>
#include <Runtime/Render/RenderFeatures/SkyLightRender.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Render/RenderPass/GBufferPass.h>
#include <Runtime/Render/RenderPass/ShadowPass.h>
#include <Runtime/Render/RenderPass/SSRPass.h>
#include <Runtime/Resource/AssetContent.h>

namespace SE
{
    struct WaterViewData
    {
        GBufferData     GBuffer;
        LightData       DirectionalLight;
        LightShadowData DirectionalLightShadow;
        Float3          SkyLightColor;
        uint32          HasReflections;
        uint32          HasDirectionalLight;
        uint32          HasDirectionalShadow;
        uint32          HasSkyLight;
        uint32          IsOrthographic;
        Float2          WorldOriginXZ;
        float           MaxWaveAmplitude;
        float           MapSpan;
    };

    String WaterPass::ToString() const
    {
        return SE_TEXT("Water");
    }

    bool WaterPass::Init()
    {
        m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/Water"));
        if (!m_Shader)
        {
            return false;
        }
        m_Shader->OnReloadingEvent.Bind<WaterPass, &WaterPass::OnShaderReloading>(this);
        return true;
    }

    void WaterPass::OnShaderReloading(Asset* pAsset)
    {
        for (int32 i = 0; i < ProgramCount; ++i)
        {
            DeleteObjectSafe(m_Pipelines[i]);
            DeleteObjectSafe(m_Programs[i]);
        }
        InvalidateResources();
    }

    void WaterPass::Dispose()
    {
        if (m_Shader)
        {
            m_Shader->OnReloadingEvent.Unbind<WaterPass, &WaterPass::OnShaderReloading>(this);
        }
        OnShaderReloading(nullptr);
        OceanGrid.Release();
        DeleteObjectSafe(m_WaterViewBuffer);
        m_Shader = nullptr;
        RendererPass<WaterPass>::Dispose();
    }

    bool WaterPass::SetupResources()
    {
        GPUDevice* device = GPUDevice::instance;
        const FormatSupport required = FormatSupport::Texture2D | FormatSupport::RenderTarget | FormatSupport::ShaderLoad;
        if (!m_Shader || !m_Shader->IsLoaded() || (device->GetPixelFormatFeatures(PixelFormat::R32_Float).Support & required) != required)
        {
            return false;
        }
        if (!m_WaterViewBuffer)
        {
            m_WaterViewBuffer = device->CreateConstantBuffer(sizeof(WaterViewData), SE_TEXT("WaterView"));
            if (!m_WaterViewBuffer)
            {
                return false;
            }
        }

        const Char* names[] = {SE_TEXT("PrepareWater"), SE_TEXT("WaterComposite")};
        for (int32 i = 0; i < ProgramCount; ++i)
        {
            if (m_Programs[i])
            {
                continue;
            }
            GPUShaderProgram* program = nullptr;
            if (!m_Shader->SelectProgram(names[i], {}, program))
            {
                return false;
            }
            auto description = GPUPipelineState::Description::DefaultFullscreenTriangle;
            if (i == WaterComposite)
            {
                description.BlendMode                       = BlendingMode::Add;
                description.BlendMode.RenderTargetWriteMask = BlendingMode::ColorWrite::RGB;
            }
            m_Programs[i] = New<ShaderProgramInstance>();
            m_Pipelines[i] = device->CreatePipelineState();
            if (!m_Pipelines[i] || !m_Programs[i]->Initialize(program) || !m_Pipelines[i]->Init(description, program))
            {
                DeleteObjectSafe(m_Pipelines[i]);
                DeleteObjectSafe(m_Programs[i]);
                return false;
            }
        }
        return true;
    }

    bool WaterPass::Render(RenderContext& renderContext, GPUTexture* pInput, GPUTexture* pOutput, const SkyLightRender& skyLight, ExponentialHeightFogRender& heightFog)
    {
        if (CheckIfSkipPass())
        {
            return false;
        }

        RenderList& list  = *renderContext.list;
        RenderView& view  = renderContext.view;
        const DrawCallsList& waterDrawList = list.DrawCallsLists[(int)DrawCallsListType::Water];
        
        if (waterDrawList.IsEmpty())
        {
            return false;
        }

        float margin = view.Near * (1.0f + Math::Abs(view.ViewInfo.X) + Math::Abs(view.ViewInfo.Y));
        if (view.IsOrthographicProjection())
        {
            margin = view.Near + Math::Abs(view.ViewInfo.X) + Math::Abs(view.ViewInfo.Y);
        }

        List<int32> surface;
        List<int32> coverage;
        Dictionary<WaterSimulation*, uint32> requestedBands;
        for (int32 index : waterDrawList.Indices)
        {
            const DrawCall& draw = list.DrawCalls[index];
            const BoundingSphere bounds(draw.ObjectPosition, draw.ObjectRadius);
            WaterDrawData water = {};
            list.WaterDraws.TryGet(draw.Material, water);
            bool visible = view.cullingFrustum.Intersects(bounds);
            if (water.IsOcean)
            {
                // A distant ring's bounding sphere can enclose the whole camera frustum.
                const float radius = draw.World.M11 * draw.Surface.GeometrySize.X * 0.5f;
                const Float3 extent(radius + MaxWaveAmplitude, MaxWaveAmplitude, radius + MaxWaveAmplitude);
                visible = view.cullingFrustum.Intersects(BoundingBox(bounds.Center - extent, bounds.Center + extent));
            }
            if (visible)
            {
                surface.Add(index);
            }

            // Test the upward ray from the eye against the sphere expanded to include the near plane.
            // A submerged camera can be below the entire sphere with the surface outside the frustum.
            Float3 offset = view.Position - bounds.Center;
            offset.Y = Math::Max(offset.Y, 0.0f);
            const float radius = bounds.Radius + margin;
            bool nearWater = offset.LengthSquared() <= radius * radius;
            if (water.IsOcean)
            {
                // Only the center and rings touching the local coverage map contribute underwater.
                // Allow two cells of slack for grid snapping at the inner edge.
                const float innerRadius = (draw.Surface.GeometrySize.X * 0.25f - 2.0f) * draw.World.M11;
                const bool center = draw.Draw.StartIndex == 0;
                nearWater = offset.Y <= MaxWaveAmplitude + margin &&
                            (center || innerRadius <= MapSpan * 0.5f + MaxWaveAmplitude);
            }
            if (nearWater)
            {
                coverage.Add(index);
            }
            if ((visible || nearWater) && water.Provider && water.Bands)
            {
                if (auto bands = requestedBands.TryGet(water.Provider))
                    *bands |= water.Bands;
                else
                    requestedBands.Add(water.Provider, water.Bands);
            }
        }

        if (surface.IsEmpty() && coverage.IsEmpty())
        {
            return false;
        }

        PROFILE_GPU_CPU("Water");
        const auto flags = GPUTextureFlags::ShaderResource | GPUTextureFlags::RenderTarget;
        GPUTexture* sceneDepth = RenderTargetPool::Get(GPUTextureDescription::New2D(pInput->Width(), pInput->Height(), PixelFormat::R32_Float, flags));
        if (!sceneDepth)
        {
            return false;
        }
        
        RENDER_TARGET_POOL_SET_NAME(sceneDepth, "Water.SceneDepth");
        GPUContext* gpu = renderContext.gpuContext;
        GPUTexture* depth = renderContext.buffers->DepthBuffer;

        for (const auto& request : requestedBands)
        {
            request.Key->Simulation.Update(gpu, *request.Key, request.Value);
        }
        auto bindWaves = [&](IMaterial* material)
        {
            WaterDrawData water = {};
            list.WaterDraws.TryGet(material, water);
            material->GetProgram()->SetUInt(SE_TEXT("WaterDraw.IsOcean"), water.IsOcean ? 1u : 0u);
            if (water.IsOcean)
            {
                material->GetProgram()->SetFloat(SE_TEXT("WaterDraw.OceanCellSize"), water.OceanCellSize);
                material->GetProgram()->SetFloat4(SE_TEXT("WaterDraw.OceanGrid"), water.OceanGrid);
            }
            WaterSimulationRender::Bind(material->GetProgram(), water.Provider, water.Bands);
        };
        {
            PROFILE_GPU_CPU("PrepareWater");
            // Preserve the original opaque depth for every surface, including overlapping meshes.
            gpu->ResetRenderTarget();
            gpu->SetViewportAndScissors(static_cast<float>(pInput->Width()), static_cast<float>(pInput->Height()));
            m_Programs[PrepareWater]->SetTexture(SE_TEXT("SceneColor"), pInput->View());
            m_Programs[PrepareWater]->SetTexture(SE_TEXT("SceneDepth"), depth->View());
            GPUTextureView* targets[] = {pOutput->View(), sceneDepth->View()};
            gpu->SetRenderTarget(ToSpan(targets, ARRAY_SIZE(targets)), nullptr);
            gpu->SetState(m_Pipelines[PrepareWater]);
            gpu->DrawFullscreenTriangle(m_Programs[PrepareWater]);
            gpu->ResetRenderTarget();
            m_Programs[PrepareWater]->SetTexture(SE_TEXT("SceneColor"), nullptr);
            m_Programs[PrepareWater]->SetTexture(SE_TEXT("SceneDepth"), nullptr);
        }

        // Sample the displaced mesh at the lake grid spacing, with a texel centered on the eye.
        constexpr int32 size = MapSize;
        WaterViewData   data = {};
        data.MapSpan         = MapSpan;
        GBufferPass::SetInputs(view, data.GBuffer);
        data.IsOrthographic   = view.IsOrthographicProjection();
        data.WorldOriginXZ    = Float2(view.Origin.X, view.Origin.Z);
        data.MaxWaveAmplitude = MaxWaveAmplitude;
        GPUTextureView* shadowMap = nullptr;
        GPUSampler* shadowSampler = nullptr;
        if (list.DirectionalLights.Count() > 0)
        {
            data.HasDirectionalLight = 1;
            data.HasDirectionalShadow = ShadowsPass::Instance().TryGetDirectionalShadow(0, data.DirectionalLightShadow, shadowMap, shadowSampler);
            list.DirectionalLights[0].SetupLightData(&data.DirectionalLight, data.HasDirectionalShadow != 0);
        }

        const auto& env = renderContext.buffers->SkyLight;
        GPUTextureView* diffuseSH = nullptr;
        GPUTextureView* sky = nullptr;
        if (env.Published >= 0)
        {
            sky                = env.Specular[env.Published]->ViewArray();
            diffuseSH          = env.Diffuse[env.Published]->View();
            data.SkyLightColor = env.Color;
            data.HasSkyLight   = 1;
        }
        GPUTextureView* preIntegratedGF = skyLight.GetPreIntegratedGF();
        const bool      canTrace        = !surface.IsEmpty() &&
                                          renderContext.buffers->SSR->IsAllocated() && SSRPass::Instance().IsReady();
        data.HasReflections = preIntegratedGF && (data.HasSkyLight || canTrace);
        gpu->UpdateCB(m_WaterViewBuffer, &data);

        const DrawPass previous = view.Pass;
        Function<void(IMaterial*)> prepareDraw = [&](IMaterial* pMaterial)
        {
            if (EnumHasAllFlags(view.Pass, DrawPass::WaterSurface))
                bindWaves(pMaterial);
            ShaderProgramInstance* program = pMaterial->GetProgram();
            program->SetConstantBuffer(SE_TEXT("WaterView"), m_WaterViewBuffer);
            program->SetTexture(SE_TEXT("SceneColorWithoutWater"), pInput->View());
            program->SetTexture(SE_TEXT("SceneDepthWithoutWater"), sceneDepth->View());
            program->SetTexture(SE_TEXT("SceneBaseColorWithoutWater"), renderContext.buffers->GBuffer0->View());
            program->SetTexture(SE_TEXT("DiffuseSH"), diffuseSH);
            program->SetTexture(SE_TEXT("WaterPreIntegratedGF"), preIntegratedGF);
            program->SetTexture(SE_TEXT("ShadowMapDir"), shadowMap);
            program->SetSampler(SE_TEXT("ShadowSamplerPCF"), shadowSampler);
        };
        GPUTextureView* ssr = nullptr;
        if (!surface.IsEmpty())
        {
            PROFILE_GPU_CPU("WaterSurface");
            GPUTextureView* targets[] = {pOutput->View(), renderContext.buffers->GBuffer1->View(), renderContext.buffers->GBuffer2->View()};
            gpu->SetRenderTarget(ToSpan(targets, ARRAY_SIZE(targets)), depth->View());
            view.Pass = DrawPass::WaterSurface;
            if (!coverage.IsEmpty())
            {
                view.Pass |= DrawPass::WaterCoverage;
            }
            IMaterial::BindParameters surfaceParams(gpu, renderContext);
            list.ExecuteDrawCalls(renderContext, surfaceParams, ToSpan(surface), list.DrawCalls, prepareDraw);
            view.Pass = previous;
            gpu->ResetRenderTarget();

            // Trace from the nearest water layer against the original opaque hierarchy and HDR.
            if (canTrace)
            {
                ssr = SSRPass::Instance().Render(renderContext, pInput, SSRSurface::Water);
            }
            if (data.HasReflections)
            {
                PROFILE_GPU_CPU("WaterComposite");
                skyLight.BindReflections(renderContext, *m_Programs[WaterComposite], ssr);
                gpu->SetRenderTarget(pOutput->View());
                gpu->SetState(m_Pipelines[WaterComposite]);
                gpu->DrawFullscreenTriangle(m_Programs[WaterComposite]);
                gpu->ResetRenderTarget();
                m_Programs[WaterComposite]->SetTexture(SE_TEXT("SSRResult"), nullptr);
            }
        }

        // Air pixels keep this result. Submerged rays below use the untouched opaque HDR instead.
        GPUTextureView* atmosphere = heightFog.Render(renderContext, pOutput->View());
        if (!coverage.IsEmpty())
        {
            PROFILE_GPU_CPU("Underwater");
            GPUTexture* waterMap = RenderTargetPool::Get(GPUTextureDescription::New2D(size, size, PixelFormat::R32G32B32A32_Float, flags));
            GPUTexture* mapDepth = RenderTargetPool::Get(GPUTextureDescription::New2D(size, size, depth->Format(), GPUTextureFlags::DepthStencil));
            if (waterMap && mapDepth)
            {
                RENDER_TARGET_POOL_SET_NAME(waterMap, "Water.Coverage");
                RENDER_TARGET_POOL_SET_NAME(mapDepth, "Water.CoverageDepth");
                // Each Water actor owns a distinct virtual material. Reserve zero for dry pixels.
                List<IMaterial*, InlinedAllocation<4>> materials;
                for (int32 index : coverage)
                {
                    materials.AddUnique(list.DrawCalls[index].Material);
                }
                gpu->ResetRenderTarget();
                gpu->Clear(waterMap->View(), Color(0, 0, 0, 0));
                gpu->ClearDepth(*mapDepth);
                gpu->SetViewportAndScissors(size, size);
                GPUTextureView* target[] = {waterMap->View()};
                gpu->SetRenderTarget(ToSpan(target, ARRAY_SIZE(target)), mapDepth->View());
                Function<void(IMaterial*)> prepareCoverage = [&](IMaterial* pMaterial)
                {
                    bindWaves(pMaterial);
                    auto program = pMaterial->GetProgram();
                    program->SetConstantBuffer(SE_TEXT("WaterView"), m_WaterViewBuffer);
                    program->SetFloat(SE_TEXT("WaterDraw.WaterIndex"), static_cast<float>(materials.Find(pMaterial) + 1));
                };
                view.Pass = DrawPass::WaterCoverage;
                IMaterial::BindParameters coverageParams(gpu, renderContext);
                list.ExecuteDrawCalls(renderContext, coverageParams, ToSpan(coverage), list.DrawCalls, prepareCoverage);
                gpu->ResetRenderTarget();
                gpu->SetViewportAndScissors(static_cast<float>(pInput->Width()), static_cast<float>(pInput->Height()));
                gpu->SetRenderTarget(pOutput->View());
                view.Pass = DrawPass::Underwater;
                const Matrix viewProjection = view.ViewProjection();
                for (int32 i = 0; i < materials.Count(); ++i)
                {
                    IMaterial* material = materials[i];
                    IMaterial::BindParameters params(gpu, renderContext);
                    material->Bind(params);
                    auto program = material->GetProgram();
                    if (!program)
                    {
                        continue;
                    }
                    prepareDraw(material);
                    const auto water = list.WaterDraws.TryGet(material);
                    float timeParam = Time::Render.UnscaledTime.GetTotalSeconds();

                    program->SetUInt(SE_TEXT("WaterDraw.IsOcean"), water && water->IsOcean ? 1u : 0u);
                    program->SetFloat(SE_TEXT("WaterDraw.WaterIndex"), static_cast<float>(i + 1));
                    program->SetFloat(SE_TEXT("ViewData.TimeParam"), timeParam);
                    program->SetUniform(SE_TEXT("ViewData.ViewMatrix"), &view.View, sizeof(Matrix));
                    program->SetUniform(SE_TEXT("ViewData.ViewProjectionMatrix"), &viewProjection, sizeof(Matrix));
                    program->SetUInt(SE_TEXT("WaterDraw.HasAirFog"), heightFog.BindAirSegment(renderContext, *program, atmosphere));
                    program->SetUInt(SE_TEXT("WaterDraw.HasWaterSSR"), ssr != nullptr);
                    program->SetTexture(SE_TEXT("WaterSSR"), ssr);
                    program->SetTexture(SE_TEXT("AirEnvironment"), sky);
                    program->SetTexture(SE_TEXT("WaterMap"), waterMap->View());
                    program->SetTexture(SE_TEXT("WaterDepth"), depth->View());
                    program->SetTexture(SE_TEXT("WaterNormals"), renderContext.buffers->GBuffer1->View());
                    gpu->DrawFullscreenTriangle(program);
                    program->SetTexture(SE_TEXT("WaterMap"), nullptr);
                    program->SetTexture(SE_TEXT("WaterDepth"), nullptr);
                    program->SetTexture(SE_TEXT("WaterNormals"), nullptr);
                    program->SetTexture(SE_TEXT("WaterSSR"), nullptr);
                }
                view.Pass = previous;
                gpu->ResetRenderTarget();
            }
            else
            {
                LOG_ERROR("Render", "Could not allocate underwater coverage targets.");
            }
            if (waterMap)
            {
                RenderTargetPool::Release(waterMap);
            }
            if (mapDepth)
            {
                RenderTargetPool::Release(mapDepth);
            }
        }
        RenderTargetPool::Release(sceneDepth);
        return true;
    }
} // namespace SE
