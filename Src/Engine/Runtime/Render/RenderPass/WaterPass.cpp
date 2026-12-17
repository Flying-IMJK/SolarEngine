#include <Runtime/Render/RenderPass/WaterPass.h>

#include <Runtime/Core/Profiler/Profiler.h>
#include <Runtime/Graphics/Base/GPULimits.h>
#include <Runtime/Graphics/Base/GPUPipelineState.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/RenderTargetPool.h>
#include <Runtime/Graphics/Shaders/GPUConstantBuffer.h>
#include <Runtime/Graphics/Shaders/ShaderProgramInstance.h>
#include <Runtime/Graphics/Textures/GPUTexture.h>
#include <Runtime/Render/RenderBuffers.h>
#include <Runtime/Render/RenderContext.h>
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
        float           SkyPadding;
        uint32          HasDirectionalLight;
        uint32          HasDirectionalShadow;
        uint32          HasSkyLight;
        uint32          IsOrthographic;
        Float2          WorldOriginXZ;
        float           MaxWaveAmplitude;
        float           Padding;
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

    bool WaterPass::Render(RenderContext& renderContext, GPUTexture* pInput, GPUTexture* pOutput, const SkyLightRender& skyLight)
    {
        auto& list = *renderContext.list;
        if (list.DrawCallsLists[(int32)DrawCallsListType::Water].IsEmpty() || CheckIfSkipPass())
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
        auto& view = renderContext.view;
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

        WaterViewData data = {};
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
        if (env.Published >= 0)
        {
            diffuseSH          = env.Diffuse[env.Published]->View();
            data.SkyLightColor = env.Color;
            data.HasSkyLight   = 1;
        }
        gpu->UpdateCB(m_WaterViewBuffer, &data);

        {
            PROFILE_GPU_CPU("WaterSurface");
            const DrawPass previous = view.Pass;
            view.Pass = DrawPass::Water;
            GPUTextureView* targets[] = {pOutput->View(), renderContext.buffers->GBuffer1->View(), renderContext.buffers->GBuffer2->View()};
            gpu->SetRenderTarget(ToSpan(targets, ARRAY_SIZE(targets)), depth->View());
            Function<void(IMaterial*)> prepareDraw = [&](IMaterial* pMaterial)
            {
                ShaderProgramInstance* program = pMaterial->GetProgram();
                program->SetConstantBuffer(SE_TEXT("WaterView"), m_WaterViewBuffer);
                program->SetTexture(SE_TEXT("SceneColorWithoutWater"), pInput->View());
                program->SetTexture(SE_TEXT("SceneDepthWithoutWater"), sceneDepth->View());
                program->SetTexture(SE_TEXT("SceneBaseColorWithoutWater"), renderContext.buffers->GBuffer0->View());
                program->SetTexture(SE_TEXT("DiffuseSH"), diffuseSH);
                program->SetTexture(SE_TEXT("ShadowMapDir"), shadowMap);
                program->SetSampler(SE_TEXT("ShadowSamplerPCF"), shadowSampler);
            };
            list.ExecuteDrawCalls(renderContext, DrawCallsListType::Water, prepareDraw);
            gpu->ResetRenderTarget();
            view.Pass = previous;
        }

        // Trace from the nearest water layer against the original opaque hierarchy and HDR.
        GPUTextureView* ssr = SSRPass::Instance().Render(renderContext, pInput, SSRSurface::Water);
        if (skyLight.GetPreIntegratedGF() && (ssr || env.Published >= 0))
        {
            PROFILE_GPU_CPU("WaterComposite");
            skyLight.BindReflections(renderContext, *m_Programs[WaterComposite], ssr);
            m_Programs[WaterComposite]->SetTexture(SE_TEXT("SceneDepth"), sceneDepth->View());
            gpu->SetRenderTarget(pOutput->View());
            gpu->SetState(m_Pipelines[WaterComposite]);
            gpu->DrawFullscreenTriangle(m_Programs[WaterComposite]);
            gpu->ResetRenderTarget();
            m_Programs[WaterComposite]->SetTexture(SE_TEXT("SceneDepth"), nullptr);
            m_Programs[WaterComposite]->SetTexture(SE_TEXT("SSRResult"), nullptr);
        }
        RenderTargetPool::Release(sceneDepth);
        return true;
    }
} // namespace SE
