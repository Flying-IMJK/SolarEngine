#include <Runtime/Render/RenderFeatures/WaterSimulationRender.h>

#include <Runtime/Engine.h>
#include <Runtime/Graphics/Base/GPULimits.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/Shaders/ShaderProgramInstance.h>
#include <Runtime/Graphics/Textures/GPUSampler.h>
#include <Runtime/Graphics/Textures/GPUTexture.h>
#include <Runtime/Level/Actors/WaterSimulation.h>
#include <Runtime/Resource/AssetContent.h>
#include <Runtime/Utilities/Time.h>

namespace SE
{
    WaterSimulationRender::~WaterSimulationRender()
    {
        Release();
    }

    void WaterSimulationRender::OnShaderReloading(Asset* pAsset)
    {
        for (auto& program : m_Programs)
        {
            DeleteObjectSafe(program);
        }
        m_Initialized = m_Published = 0;
    }

    bool WaterSimulationRender::AllocateTexture(GPUTexture*& texture, const Char* name, PixelFormat format, bool mipChain)
    {
        if (!texture)
        {
            texture = GPUDevice::instance->CreateTexture(name);
        }

        if (!texture)
        {
            return false;
        }

        auto flags = GPUTextureFlags::ShaderResource | GPUTextureFlags::UnorderedAccess;
        int mipCount = 1;
        if (mipChain)
        {
            flags |= GPUTextureFlags::PerMipViews;
            mipCount = 9;
        }
        if (!texture->IsAllocated() &&
            !texture->Init(GPUTextureDescription::New2D(256, 256, mipCount, format, flags)))
        {
            LOG_ERROR("Render", "Cannot allocate water FFT texture {0}.", String(name));
            DeleteObjectSafe(texture);
            return false;
        }
        return true;
    }

    void WaterSimulationRender::Release()
    {
        if (m_Shader)
        {
            m_Shader->OnReloadingEvent.Unbind<WaterSimulationRender, &WaterSimulationRender::OnShaderReloading>(this);
        }
        OnShaderReloading(nullptr);
        m_Shader = nullptr;
        DeleteObjectSafe(m_Sampler);
        for (auto& texture : m_Work)
        {
            DeleteObjectSafe(texture);
        }
        for (auto& band : m_Bands)
        {
            DeleteObjectSafe(band.Initial);
            DeleteObjectSafe(band.Displacement);
            DeleteObjectSafe(band.Derivatives);
            DeleteObjectSafe(band.SlopeMoment);
        }
        m_Frame = ~uint64(0);
        m_Time = 0;
    }

    bool WaterSimulationRender::SetupResources()
    {
        if (!m_Shader)
        {
            auto device = GPUDevice::instance;
            const FormatSupport required = FormatSupport::Texture2D | FormatSupport::ShaderSample | FormatSupport::TypedUnorderedAccessView;
            if (!device->GetGPULimits().HasCompute ||
                (device->GetPixelFormatFeatures(PixelFormat::R32_Float).Support & required) != required ||
                (device->GetPixelFormatFeatures(PixelFormat::R16G16B16A16_Float).Support & required) != required ||
                (device->GetPixelFormatFeatures(PixelFormat::R32G32B32A32_Float).Support & required) != required)
            {
                LOG_ERROR("Render", "Water FFT requires compute and sampleable R32F/RGBA16F/RGBA32F storage images.");
                return false;
            }
            m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/WaterSimulation"));
            if (!m_Shader)
            {
                LOG_ERROR("Render", "Cannot load WaterSimulation shader.");
                return false;
            }
            m_Shader->OnReloadingEvent.Bind<WaterSimulationRender, &WaterSimulationRender::OnShaderReloading>(this);
        }
        if (!m_Shader->IsLoaded())
        {
            return false;
        }

        if (!m_Sampler)
        {
            auto device        = GPUDevice::instance;
            auto desc          = GPUSamplerDescription::New(GPUSamplerFilter::Anisotropic, GPUSamplerAddressMode::Wrap);
            desc.MaxAnisotropy = Math::Min(8, static_cast<int32>(device->GetGPULimits().MaximumSamplerAnisotropy));
            m_Sampler          = device->CreateSampler();
            if (!m_Sampler || !m_Sampler->Init(desc))
            {
                LOG_ERROR("Render", "Cannot initialize water FFT sampler.");
                DeleteObjectSafe(m_Sampler);
                return false;
            }
        }

        const Char* names[] = {SE_TEXT("InitializeSpectrum"), SE_TEXT("EvolveSpectrum"), SE_TEXT("TransformRows"), SE_TEXT("TransformColumns"), SE_TEXT("BuildMips")};
        for (int32 i = 0; i < ProgramCount; ++i)
        {
            if (m_Programs[i])
                continue;
            GPUShaderProgram* program = nullptr;
            m_Programs[i] = New<ShaderProgramInstance>();
            if (!m_Shader->SelectProgram(names[i], {}, program) || !m_Programs[i]->Initialize(program))
            {
                LOG_ERROR("Render", "Cannot initialize water FFT program {0}.", String(names[i]));
                DeleteObjectSafe(m_Programs[i]);
                return false;
            }
        }
        return true;
    }

    void WaterSimulationRender::Update(GPUContext* pContext, const WaterSimulation& settings)
    {
        if (!SetupResources())
        {
            return;
        }

        if (m_Frame != Engine::FrameCount)
        {
            m_Frame = Engine::FrameCount;
            const Float4 wind(Math::Max(settings.WindSpeed, 0.0f), settings.WindDirection * Math::DegreesToRadians,
                              Math::Max(settings.Fetch, 1.0f), Math::Clamp(settings.PeakEnhancement, 1.0f, 10.0f));
            const float  spread = Math::Saturate(settings.DirectionalSpread);
            const uint32 seed   = static_cast<uint32>(settings.RandomSeed);
            if (wind != m_Wind || spread != m_Spread || seed != m_Seed)
            {
                m_Wind        = wind;
                m_Spread      = spread;
                m_Seed        = seed;
                m_Initialized = m_Published = 0;
            }
            m_Amplitude  = Float4(settings.SwellsAmplitude, settings.WavesAmplitude, settings.RipplesAmplitude, 0);
            m_Choppiness = Float4(settings.SwellsChoppiness, settings.WavesChoppiness, settings.RipplesChoppiness, 0);
            if (settings.TimeScale > 0)
            {
                m_Time += Time::Render.UnscaledDeltaTime.GetTotalSeconds() * settings.TimeScale;
                m_Published = 0;
            }
        }

        uint32 bands = 0;
        for (uint32 i = 0; i < 3; ++i)
        {
            if (m_Amplitude.Raw[i] > 0)
            {
                bands |= 1u << i;
            }
        }

        bands &= ~m_Published;
        if (!bands)
        {
            return;
        }


        for (auto& texture : m_Work)
        {
            if (!AllocateTexture(texture, SE_TEXT("Water.FFTWork"), PixelFormat::R32G32B32A32_Float))
            {
                return;
            }
        }

        pContext->ResetRenderTarget();
        for (uint32 i = 0; i < 3; ++i)
        {
            const uint32 bit = 1u << i;
            if (!(bands & bit))
                continue;
            auto& band = m_Bands[i];
            if (!AllocateTexture(band.Initial, SE_TEXT("Water.InitialSpectrum"), PixelFormat::R32G32B32A32_Float) ||
                !AllocateTexture(band.Displacement, SE_TEXT("Water.Displacement"), PixelFormat::R16G16B16A16_Float, true) ||
                !AllocateTexture(band.Derivatives, SE_TEXT("Water.Derivatives"), PixelFormat::R16G16B16A16_Float, true) ||
                !AllocateTexture(band.SlopeMoment, SE_TEXT("Water.SlopeMoment"), PixelFormat::R32_Float, true))
            {
                continue;
            }

            struct SpectrumData
            {
                Float4 Wind;
                float  Spread;
                uint32 Seed;
                uint32 Band;
                float  Time;
            } data = {m_Wind, m_Spread, m_Seed, i, static_cast<float>(m_Time)};
            if (!(m_Initialized & bit))
            {
                auto program = m_Programs[InitializeSpectrum];
                program->SetConstantBuffer(SE_TEXT("spectrum"), &data, sizeof(data));
                program->SetTexture(SE_TEXT("InitialOutput"), band.Initial->View());
                pContext->Dispatch(*program, 32, 32, 1);
                m_Initialized |= bit;
            }

            auto evolve = m_Programs[EvolveSpectrum];
            evolve->SetConstantBuffer(SE_TEXT("spectrum"), &data, sizeof(data));
            evolve->SetTexture(SE_TEXT("Initial"), band.Initial->View());
            evolve->SetTexture(SE_TEXT("OutputA"), m_Work[0]->View());
            evolve->SetTexture(SE_TEXT("OutputB"), m_Work[1]->View());
            pContext->Dispatch(*evolve, 32, 32, 1);

            auto rows = m_Programs[TransformRows];
            rows->SetTexture(SE_TEXT("InputA"), m_Work[0]->View());
            rows->SetTexture(SE_TEXT("InputB"), m_Work[1]->View());
            rows->SetTexture(SE_TEXT("OutputA"), m_Work[2]->View());
            rows->SetTexture(SE_TEXT("OutputB"), m_Work[3]->View());
            pContext->Dispatch(*rows, 256, 1, 1);

            auto columns = m_Programs[TransformColumns];
            columns->SetTexture(SE_TEXT("InputA"), m_Work[2]->View());
            columns->SetTexture(SE_TEXT("InputB"), m_Work[3]->View());
            columns->SetTexture(SE_TEXT("OutputA"), band.Displacement->View(0, 0));
            columns->SetTexture(SE_TEXT("OutputB"), band.Derivatives->View(0, 0));
            columns->SetTexture(SE_TEXT("OutputMoment"), band.SlopeMoment->View(0, 0));
            pContext->Dispatch(*columns, 256, 1, 1);
            // Each dispatch reduces two levels of the 256-square FFT and reads only the preceding mip.
            auto mips = m_Programs[BuildMips];
            for (int32 mip = 1; mip < band.Displacement->MipLevels(); mip += 2)
            {
                mips->SetTexture(SE_TEXT("InputA"), band.Displacement->View(0, mip - 1));
                mips->SetTexture(SE_TEXT("InputB"), band.Derivatives->View(0, mip - 1));
                mips->SetTexture(SE_TEXT("InputMoment"), band.SlopeMoment->View(0, mip - 1));
                mips->SetTexture(SE_TEXT("OutputA"), band.Displacement->View(0, mip));
                mips->SetTexture(SE_TEXT("OutputB"), band.Derivatives->View(0, mip));
                mips->SetTexture(SE_TEXT("OutputMoment"), band.SlopeMoment->View(0, mip));
                mips->SetTexture(SE_TEXT("NextA"), band.Displacement->View(0, mip + 1));
                mips->SetTexture(SE_TEXT("NextB"), band.Derivatives->View(0, mip + 1));
                mips->SetTexture(SE_TEXT("NextMoment"), band.SlopeMoment->View(0, mip + 1));
                const int32 groups = ((256 >> mip) + 7) / 8;
                pContext->Dispatch(*mips, groups, groups, 1);
            }
            m_Published |= bit;
        }
    }

    void WaterSimulationRender::Bind(ShaderProgramInstance* pProgram, const WaterSimulation* pProvider)
    {
        const auto* simulation = pProvider ? &pProvider->Simulation : nullptr;
        const Char* displacement[] = {SE_TEXT("FFTDisplacement0"), SE_TEXT("FFTDisplacement1"), SE_TEXT("FFTDisplacement2")};
        const Char* derivatives[]  = {SE_TEXT("FFTDerivatives0"), SE_TEXT("FFTDerivatives1"), SE_TEXT("FFTDerivatives2")};
        const Char* moments[]      = {SE_TEXT("FFTSlopeMoment0"), SE_TEXT("FFTSlopeMoment1"), SE_TEXT("FFTSlopeMoment2")};
        pProgram->SetSampler(SE_TEXT("FFTAnisotropicWrap"), simulation ? simulation->m_Sampler : nullptr);
        struct
        {
            Float4 Amplitude;
            Float4 Choppiness;
        } data = {Float4::Zero, Float4::Zero};
        for (uint32 i = 0; i < 3; ++i)
        {
            const bool active = simulation && (simulation->m_Published & (1u << i)) && simulation->m_Amplitude.Raw[i] > 0;
            if (active)
            {
                data.Amplitude.Raw[i]  = simulation->m_Amplitude.Raw[i];
                data.Choppiness.Raw[i] = simulation->m_Choppiness.Raw[i];
            }
            pProgram->SetTexture(displacement[i], active ? simulation->m_Bands[i].Displacement->View() : nullptr);
            pProgram->SetTexture(derivatives[i], active ? simulation->m_Bands[i].Derivatives->View() : nullptr);
            pProgram->SetTexture(moments[i], active ? simulation->m_Bands[i].SlopeMoment->View() : nullptr);
        }
        pProgram->SetConstantBuffer(SE_TEXT("WaterFFT"), &data, sizeof(data));
    }
} // namespace SE
