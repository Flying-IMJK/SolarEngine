#include <Runtime/Render/RenderFeatures/SkyLightRender.h>

#include "Runtime/Core/Profiler/Profiler.h"

#include <Runtime/Graphics/Base/GPUPipelineState.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/Shaders/ShaderProgramInstance.h>
#include <Runtime/Render/Assets/Texture/CubeTexture.h>
#include <Runtime/Render/RenderBuffers.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Render/RenderPass/GBufferPass.h>
#include <Runtime/Render/RenderTask.h>
#include <Runtime/Render/Renderer.h>

namespace SE
{
    static constexpr int32 EnvironmentSize = 128;
    static constexpr int32 CubeFaces = 6;

    struct SkyLightFilterData
    {
        uint32 Face;
        uint32 Mip;
        float LastMip;
        float SourceSize;
        Float3 LowerHemisphereColor;
        uint32 LowerHemisphereIsSolidColor;
    };

    SkyLightRender::~SkyLightRender()
    {
        if (m_Shader)
            m_Shader->OnReloadingEvent.Unbind<SkyLightRender, &SkyLightRender::OnShaderReloading>(this);
        OnShaderReloading(nullptr);
    }

    void SkyLightRender::OnShaderReloading(Asset* asset)
    {
        ++m_ShaderVersion;
        DeleteObjectSafe(m_PreIntegratedGF);
        for (int32 i = 0; i < ProgramCount; ++i)
        {
            DeleteObjectSafe(m_Pipelines[i]);
            DeleteObjectSafe(m_Programs[i]);
        }
    }

    bool SkyLightRender::SetupResources()
    {
        if (!m_Shader)
        {
            m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/SkyLight"));
            if (!m_Shader)
                return false;
            m_Shader->OnReloadingEvent.Bind<SkyLightRender, &SkyLightRender::OnShaderReloading>(this);
        }
        if (!m_Shader->IsLoaded())
            return false;

        const Char* names[] = {SE_TEXT("PrepareSource"), SE_TEXT("DownsampleFace"), SE_TEXT("ProjectDiffuse"),
                               SE_TEXT("FilterSpecular"), SE_TEXT("IntegrateGF"), SE_TEXT("ApplyEnvironment")};
        for (int32 i = 0; i < ProgramCount; ++i)
        {
            if (m_Programs[i])
                continue;
            GPUShaderProgram* program = nullptr;
            if (!m_Shader->SelectProgram(names[i], {}, program))
                return false;
            auto description = GPUPipelineState::Description::DefaultFullscreenTriangle;
            if (i == ApplyEnvironment)
            {
                description.BlendMode = BlendingMode::Add;
                description.BlendMode.RenderTargetWriteMask = BlendingMode::ColorWrite::RGB;
            }
            m_Pipelines[i] = GPUDevice::instance->CreatePipelineState();
            if (!m_Pipelines[i] || !m_Pipelines[i]->Init(description, program))
            {
                DeleteObjectSafe(m_Pipelines[i]);
                return false;
            }
            m_Programs[i] = New<ShaderProgramInstance>();
            if (!m_Programs[i]->Initialize(program))
            {
                DeleteObjectSafe(m_Programs[i]);
                DeleteObjectSafe(m_Pipelines[i]);
                return false;
            }
        }
        return true;
    }

    static bool PrepareTexture(GPUTexture*& texture, const Char* name, const GPUTextureDescription& description)
    {
        if (!texture)
            texture = GPUDevice::instance->CreateTexture(name);
        return texture && (texture->IsAllocated() || texture->Init(description));
    }

    bool SkyLightRender::PrepareSourceMips(RenderContext& context, GPUTextureView* pInput)
    {
        PROFILE_GPU_CPU("Parpare");

        const auto& env = context.buffers->SkyLight;
        auto gpu = context.gpuContext;
        auto source = env.Source;
        auto prepare = m_Programs[PrepareSource];
        auto downsample = m_Programs[DownsampleFace];
        SkyLightFilterData data = {};
        data.SourceSize = static_cast<float>(source->Width());
        data.LowerHemisphereColor = env.LowerHemisphereColor;
        data.LowerHemisphereIsSolidColor = env.LowerHemisphereIsSolidColor;
        prepare->SetTexture(SE_TEXT("Environment"), pInput);

        for (int32 mip = 0; mip < source->MipLevels(); ++mip)
        {
            const int32 size = Math::Max(1, source->Width() >> mip);
            gpu->SetViewportAndScissors(size, size);
            for (int32 face = 0; face < CubeFaces; ++face)
            {
                if (mip == 0)
                {
                    data.Face = face;
                    prepare->SetConstantBuffer(SE_TEXT("filterData"), &data, sizeof(data));
                }
                else
                {
                    downsample->SetTexture(SE_TEXT("PreviousFaceMip"), source->View(face, mip - 1));
                }

                // Only the parent face/mip is bound for reading during downsampling.
                gpu->SetRenderTarget(source->View(face, mip));
                gpu->SetState(m_Pipelines[mip == 0 ? PrepareSource : DownsampleFace]);
                gpu->DrawFullscreenTriangle(mip == 0 ? prepare : downsample);
            }
        }
        return true;
    }

    void SkyLightRender::UpdateEnvironment(RenderContext& context)
    {
        if (!SetupResources())
        {
            return;
        }

        PROFILE_GPU_CPU("EnvironmentMap");

        auto& env = context.buffers->SkyLight;
        const RendererSkyLightData* light = nullptr;
        for (const auto& candidate : context.list->SkyLights)
        {
            if (!light || candidate.EnableOrder > light->EnableOrder)
            {
                light = &candidate;
            }
        }

        const bool realtime = light && light->Realtime;
        CubeTexture* image = light && !realtime ? light->Image.Get() : nullptr;
        const int32 resident = realtime ? context.list->SkyResidentMips : (image && image->IsLoaded() ? image->GetResidentMipLevels() : 0);
        if (!light || (realtime ? !context.list->SkyID.IsValid() : resident == 0))
        {
            env.Published = -1;
            env.NextFace = env.NextMip = 0;
            return;
        }

        const UID skyID = realtime ? context.list->SkyID : UID::Empty;
        const UID imageID = realtime ? context.list->SkyImageID : image->GetID();
        const uint64 revision = realtime ? context.list->SkyImageRevision : light->ImageRevision;
        env.Color = light->Color;
        if (env.LightID != light->ID || env.EnableOrder != light->EnableOrder || env.Realtime != realtime ||
            env.SkyID != skyID || env.ShaderVersion != m_ShaderVersion || (!realtime && env.ImageID != imageID) ||
            (realtime && env.ImageID.IsValid() != imageID.IsValid()))
        {
            env.Published = -1;
            env.NextFace = env.NextMip = 0;
        }
        else if (env.ImageID != imageID || env.ImageRevision != revision || env.ResidentMips != resident ||
                 env.LowerHemisphereIsSolidColor != light->LowerHemisphereIsSolidColor ||
                 (light->LowerHemisphereIsSolidColor && env.LowerHemisphereColor != light->LowerHemisphereColor))
        {
            // Restart from a coherent input if the same sky changes during a multi-frame capture.
            env.NextFace = env.NextMip = 0;
            if (!realtime)
                env.Published = -1;
        }
        else if (!realtime && env.Published >= 0)
        {
            return;
        }

        env.LightID = light->ID;
        env.EnableOrder = light->EnableOrder;
        env.SkyID = skyID;
        env.Realtime = realtime;
        env.ImageID = imageID;
        env.ImageRevision = revision;
        env.ResidentMips = resident;
        env.ShaderVersion = m_ShaderVersion;
        env.LowerHemisphereIsSolidColor = light->LowerHemisphereIsSolidColor;
        env.LowerHemisphereColor = light->LowerHemisphereColor;


        const int32 write = env.Published == 0 ? 1 : 0;
        const auto flags = GPUTextureFlags::RenderTarget | GPUTextureFlags::ShaderResource;
        const auto cubeFlags = flags | GPUTextureFlags::PerMipViews;
        const auto format = PixelFormat::R32G32B32A32_Float;
        if (!PrepareTexture(env.Source, SE_TEXT("SkyLight.Source"), GPUTextureDescription::NewCube(EnvironmentSize, 0, format, cubeFlags)) ||
            !PrepareTexture(env.Diffuse[write], SE_TEXT("SkyLight.DiffuseSH"), GPUTextureDescription::New2D(9, 1, format, flags, 1)) ||
            !PrepareTexture(env.Specular[write], SE_TEXT("SkyLight.Specular"), GPUTextureDescription::NewCube(EnvironmentSize, 0, format, cubeFlags)))
            return;

        const bool incremental = realtime && env.Published >= 0;
        GPUTextureView* input;
        if (realtime)
        {
            if (!PrepareTexture(env.Capture, SE_TEXT("SkyLight.Capture"), GPUTextureDescription::NewCube(EnvironmentSize, 1, format, cubeFlags)))
                return;
            if (env.NextFace < CubeFaces)
            {
                if (env.NextFace == 0)
                    env.CapturePosition = light->Position;
                const int32 count = incremental ? 1 : CubeFaces;
                if (!Renderer::CaptureSky(context, env.CapturePosition, env.Capture, env.NextFace, count))
                {
                    env.NextFace = env.NextMip = 0;
                    return;
                }
                env.NextFace += count;
                if (incremental)
                    return;
            }
            input = env.Capture->ViewArray();
        }
        else
        {
            input = image->GetTexture()->View();
        }

        auto gpu = context.gpuContext;
        const int32 mipCount = env.Specular[write]->MipLevels();
        const int32 endMip = incremental ? env.NextMip + 1 : mipCount;
        if (!m_PreIntegratedGF || !m_PreIntegratedGF->IsAllocated())
        {
            constexpr int32 width = 128;
            constexpr int32 height = 32;
            if (!PrepareTexture(m_PreIntegratedGF, SE_TEXT("SkyLight.PreIntegratedGF"),
                                GPUTextureDescription::New2D(width, height, PixelFormat::R16G16_Float, flags, 1)))
                return;
            gpu->SetRenderTarget(m_PreIntegratedGF->View());
            gpu->SetViewportAndScissors(width, height);
            gpu->SetState(m_Pipelines[IntegrateGF]);
            gpu->DrawFullscreenTriangle(m_Programs[IntegrateGF]);
        }

        auto filter = m_Programs[FilterSpecular];
        bool submitted = env.NextMip != 0 || PrepareSourceMips(context, input);
        if (submitted)
        {
            filter->SetTexture(SE_TEXT("Environment"), env.Source->ViewArray());
        }
        SkyLightFilterData data = {};
        data.LastMip = static_cast<float>(mipCount - 1);
        data.SourceSize = static_cast<float>(env.Source->Width());
        for (int32 mip = env.NextMip; submitted && mip < endMip; ++mip)
        {
            const int32 size = Math::Max(1, EnvironmentSize >> mip);
            gpu->SetViewportAndScissors(size, size);
            for (int32 face = 0; face < CubeFaces; ++face)
            {
                data.Face = face;
                data.Mip = mip;
                filter->SetConstantBuffer(SE_TEXT("filterData"), &data, sizeof(data));
                gpu->SetRenderTarget(env.Specular[write]->View(face, mip));
                gpu->SetState(m_Pipelines[FilterSpecular]);
                gpu->DrawFullscreenTriangle(filter);
            }
        }
        if (submitted && endMip == mipCount)
        {
            // Realtime SH reads the finished work cube before the pair is published.
            auto project = m_Programs[ProjectDiffuse];
            auto irradianceSource = realtime ? env.Specular[write] : env.Source;
            project->SetTexture(SE_TEXT("Environment"), irradianceSource->ViewArray());
            gpu->SetRenderTarget(env.Diffuse[write]->View());
            gpu->SetViewportAndScissors(9, 1);
            gpu->SetState(m_Pipelines[ProjectDiffuse]);
            gpu->DrawFullscreenTriangle(project);
        }
        gpu->ResetRenderTarget();
        gpu->SetViewportAndScissors(context.task->GetViewport());
        if (!submitted)
            return;
        env.NextMip = endMip;
        if (endMip == mipCount)
        {
            env.Published = write;
            env.NextFace = env.NextMip = 0;
        }
    }

    void SkyLightRender::Render(RenderContext& context, GPUTexture* lightBuffer)
    {
        auto buffers = context.buffers;
        const auto& env = buffers->SkyLight;
        auto program = m_Programs[ApplyEnvironment];
        if (env.Published < 0 || !program || !m_PreIntegratedGF)
            return;
        auto specular = env.Specular[env.Published];
        struct EnvironmentData
        {
            GBufferData GBuffer;
            Float3 Color;
            float LastMip;
            Float4 OrthoViewDirection;
        } data;
        GBufferPass::SetInputs(context.view, data.GBuffer);
        data.Color = env.Color;
        data.OrthoViewDirection = Float4(-context.view.Direction, context.view.IsOrthographicProjection() ? 1.0f : 0.0f);
        data.LastMip = static_cast<float>(specular->MipLevels() - 1);
        program->SetConstantBuffer(SE_TEXT("lighting"), &data, sizeof(data));
        program->SetTexture(SE_TEXT("GBuffer0"), buffers->GBuffer0->View());
        program->SetTexture(SE_TEXT("GBuffer1"), buffers->GBuffer1->View());
        program->SetTexture(SE_TEXT("GBuffer2"), buffers->GBuffer2->View());
        program->SetTexture(SE_TEXT("Depth"), buffers->DepthBuffer->View());
        program->SetTexture(SE_TEXT("PreIntegratedGF"), m_PreIntegratedGF->View());
        program->SetTexture(SE_TEXT("DiffuseSH"), env.Diffuse[env.Published]->View());
        program->SetTexture(SE_TEXT("Environment"), specular->ViewArray());
        auto gpu = context.gpuContext;
        gpu->SetRenderTarget(lightBuffer->View());
        gpu->SetState(m_Pipelines[ApplyEnvironment]);
        gpu->DrawFullscreenTriangle(program);
        gpu->ResetRenderTarget();
    }
}
