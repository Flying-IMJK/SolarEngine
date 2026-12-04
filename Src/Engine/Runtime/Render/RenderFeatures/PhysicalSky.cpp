#include <Runtime/Render/RenderFeatures/PhysicalSky.h>

#include <Runtime/Core/Profiler/Profiler.h>
#include <Runtime/Graphics/Base/GPUPipelineState.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/Textures/GPUSampler.h>
#include <Runtime/Graphics/Textures/GPUTexture.h>
#include <Runtime/Render/RenderBuffers.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Resource/AssetContent.h>

namespace SE
{
    PhysicalSky::~PhysicalSky()
    {
        if (m_Shader)
        {
            m_Shader->OnReloadingEvent.Unbind<PhysicalSky, &PhysicalSky::OnShaderReloading>(this);
        }
        OnShaderReloading(nullptr);
        DeleteObjectSafe(m_Sampler);
    }

    void PhysicalSky::OnShaderReloading(Asset* pAsset)
    {
        // Release objects that reference immutable programs before the asset replaces them.
        DeleteObjectSafe(m_Pipeline);
        DeleteObjectSafe(m_Program);
        DeleteObjectSafe(m_CapturePipeline);
        DeleteObjectSafe(m_CaptureProgram);
    }

    bool PhysicalSky::SetupResources(bool capture)
    {
        auto device = GPUDevice::instance;
        if (!m_Shader)
        {
            m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/PhysicalSky"));
            if (!m_Shader)
            {
                LOG_ERROR("Render", "Cannot load PhysicalSky shader.");
                return false;
            }
            m_Shader->OnReloadingEvent.Bind<PhysicalSky, &PhysicalSky::OnShaderReloading>(this);
        }
        if (!m_Shader->IsLoaded())
        {
            return false;
        }
        if (!m_Sampler)
        {
            m_Sampler = device->CreateSampler();
            if (!m_Sampler || !m_Sampler->Init(GPUSamplerDescription::New(GPUSamplerFilter::Bilinear, GPUSamplerAddressMode::Clamp)))
            {
                DeleteObjectSafe(m_Sampler);
                return false;
            }
        }
        auto& pipeline = capture ? m_CapturePipeline : m_Pipeline;
        auto& instance = capture ? m_CaptureProgram : m_Program;
        if (pipeline && instance)
        {
            return true;
        }

        GPUShaderProgram* program = nullptr;
        if (!m_Shader->SelectProgram(capture ? SE_TEXT("CapturePhysicalSky") : SE_TEXT("PhysicalSky"), {}, program))
        {
            return false;
        }
        auto description = GPUPipelineState::Description::DefaultFullscreenTriangle;
        description.DepthEnable = !capture;
        description.DepthWriteEnable = false;
        description.DepthFunc = ComparisonFunc::Equal;
        pipeline = device->CreatePipelineState();
        if (!pipeline || !pipeline->Init(description, program))
        {
            DeleteObjectSafe(pipeline);
            return false;
        }
        instance = New<ShaderProgramInstance>();
        if (!instance->Initialize(program))
        {
            OnShaderReloading(nullptr);
            return false;
        }
        return true;
    }

    void PhysicalSky::Render(RenderContext& renderContext)
    {
        if (!SetupResources(false))
        {
            return;
        }

        auto buffers = renderContext.buffers;
        if (!buffers->SkyAtmosphereLutsSubmitted)
        {
            return;
        }
        GPUTexture* textures[] = {buffers->SkyAtmosphereTransmittanceLut, buffers->SkyAtmosphereMultiScatteringLut, buffers->SkyAtmosphereSkyViewLut};
        for (auto texture : textures)
        {
            if (!texture || !texture->IsAllocated())
            {
                return;
            }
        }

        PROFILE_GPU_CPU("PhysicalSky");
        struct SkyData
        {
            SkyAtmosphereParameters Atmosphere;
            SkyAtmosphereViewParameters View;
        } data = {buffers->SkyAtmosphereCachedParameters, buffers->SkyAtmosphereView};

        // Use the same view/atmosphere snapshot that produced this view's LUTs.
        m_Program->SetConstantBuffer(SE_TEXT("data"), &data, sizeof(data));
        m_Program->SetTexture(SE_TEXT("TransmittanceLut"), textures[0]->View());
        m_Program->SetTexture(SE_TEXT("MultiScatteringLut"), textures[1]->View());
        m_Program->SetTexture(SE_TEXT("SkyViewLut"), textures[2]->View());
        m_Program->SetSampler(SE_TEXT("AtmosphereSampler"), m_Sampler);
        renderContext.gpuContext->SetState(m_Pipeline);
        renderContext.gpuContext->DrawFullscreenTriangle(m_Program);
    }
    bool PhysicalSky::CaptureFace(RenderContext& context, int32 face)
    {
        if (!SetupResources(true))
            return false;
        auto buffers = context.buffers;
        struct SkyData
        {
            SkyAtmosphereParameters Atmosphere;
            SkyAtmosphereViewParameters View;
        } data = {buffers->CaptureAtmosphere, buffers->CaptureSkyView};
        const uint32 faceData[4] = {static_cast<uint32>(face), 0, 0, 0};
        m_CaptureProgram->SetConstantBuffer(SE_TEXT("data"), &data, sizeof(data));
        m_CaptureProgram->SetConstantBuffer(SE_TEXT("captureFace"), faceData, sizeof(faceData));
        m_CaptureProgram->SetTexture(SE_TEXT("TransmittanceLut"), buffers->SkyAtmosphereTransmittanceLut->View());
        m_CaptureProgram->SetTexture(SE_TEXT("MultiScatteringLut"), buffers->SkyAtmosphereMultiScatteringLut->View());
        m_CaptureProgram->SetTexture(SE_TEXT("SkyViewLut"), buffers->CaptureSkyViewLut->View());
        m_CaptureProgram->SetSampler(SE_TEXT("AtmosphereSampler"), m_Sampler);
        context.gpuContext->SetState(m_CapturePipeline);
        context.gpuContext->DrawFullscreenTriangle(m_CaptureProgram);
        return true;
    }
} // namespace SE
