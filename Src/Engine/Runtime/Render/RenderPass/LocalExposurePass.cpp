#include <Runtime/Render/RenderPass/LocalExposurePass.h>

#include <Runtime/Core/Math/Color.h>
#include <Runtime/Core/Profiler/Profiler.h>
#include <Runtime/Graphics/Base/GPULimits.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/RenderTargetPool.h>
#include <Runtime/Graphics/Textures/GPUSampler.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Resource/AssetContent.h>

namespace SE
{
    String LocalExposurePass::ToString() const { return SE_TEXT("LocalExposure"); }

    void LocalExposurePass::OnShaderReloading(Asset* pAsset)
    {
        DeleteObjectSafe(m_BuildGrid);
        DeleteObjectSafe(m_BlurGrid);
        DeleteObjectSafe(m_Resolve);
        InvalidateResources();
    }

    void LocalExposurePass::Dispose()
    {
        if (m_Shader)
            m_Shader->OnReloadingEvent.Unbind<LocalExposurePass, &LocalExposurePass::OnShaderReloading>(this);
        OnShaderReloading(nullptr);
        DeleteObjectSafe(m_Sampler);
        m_Shader = nullptr;
        RendererPass::Dispose();
    }

    bool LocalExposurePass::SetupResources()
    {
        auto                device      = GPUDevice::instance;
        const FormatSupport gridSupport = FormatSupport::Texture3D | FormatSupport::ShaderLoad | FormatSupport::ShaderSample | FormatSupport::TypedUnorderedAccessView;
        const FormatSupport evSupport   = FormatSupport::Texture2D | FormatSupport::ShaderLoad | FormatSupport::TypedUnorderedAccessView;
        if (!device->GetGPULimits().HasCompute || (device->GetPixelFormatFeatures(PixelFormat::R32G32B32A32_Float).Support & gridSupport) != gridSupport ||
            (device->GetPixelFormatFeatures(PixelFormat::R32_Float).Support & evSupport) != evSupport)
        {
            LOG_ERROR("Render", "Local exposure requires a filterable RGBA32F storage volume and R32F correction texture.");
            return false;
        }

        if (!m_Shader || !m_Shader->IsLoaded())
            return false;
        if (!m_Sampler)
        {
            m_Sampler = device->CreateSampler();
            if (!m_Sampler || !m_Sampler->Init(GPUSamplerDescription::New(GPUSamplerFilter::Bilinear, GPUSamplerAddressMode::Clamp)))
            {
                DeleteObjectSafe(m_Sampler);
                return false;
            }
        }

        ShaderProgramInstance** instances[] = {&m_BuildGrid, &m_BlurGrid, &m_Resolve};
        const Char*             names[]     = {SE_TEXT("BuildGrid"), SE_TEXT("BlurGrid"), SE_TEXT("ResolveEV")};
        for (int32 i = 0; i < ARRAY_SIZE(instances); ++i)
        {
            if (*instances[i])
                continue;
            *instances[i] = New<ShaderProgramInstance>();
            if (!m_Shader->SelectProgram(names[i], {}, *instances[i]))
            {
                LOG_ERROR("Render", "Cannot prepare local exposure program {0}.", names[i]);
                DeleteObjectSafe(*instances[i]);
                return false;
            }
        }
        return true;
    }

    GPUTexture* LocalExposurePass::Render(RenderContext& renderContext, GPUTexture* pScene, GPUTexture* pExposure)
    {
        const auto& settings = renderContext.list->PostSettings.LocalExposure;
        if (!settings.Enabled || !(settings.MaxCorrectionEV > 0.0f) || Math::IsNan(settings.SpatialRange) || (settings.HighlightContrast == 1.0f && settings.ShadowContrast == 1.0f && settings.DetailStrength == 1.0f))
            return nullptr;
        PROFILE_GPU_CPU("Local Exposure");
        if (!m_Shader)
        {
            m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/PostProcess/LocalExposure"));
            if (!m_Shader)
            {
                LOG_ERROR("Render", "Cannot load the local exposure shader.");
                return nullptr;
            }
            m_Shader->OnReloadingEvent.Bind<LocalExposurePass, &LocalExposurePass::OnShaderReloading>(this);
        }
        // A one-shot preview cannot pick up a pending shader on a later frame.
        if (renderContext.view.IsSingleFrame && !m_Shader->IsLoaded() && !m_Shader->WaitForLoaded())
            return nullptr;
        if (CheckIfSkipPass())
            return nullptr;

        const int32 width      = pScene->Width();
        const int32 height     = pScene->Height();
        const int32 tileSize   = Math::Clamp(Math::RoundToInt(Math::Saturate(settings.SpatialRange) * Math::Min(width, height)), 8, 64);
        const int32 gridWidth  = (width + tileSize - 1) / tileSize;
        const int32 gridHeight = (height + tileSize - 1) / tileSize;
        const int32 bins       = 16;
        const auto  flags      = GPUTextureFlags::ShaderResource | GPUTextureFlags::UnorderedAccess;
        const auto  gridDesc   = GPUTextureDescription::New3D(gridWidth, gridHeight, bins, PixelFormat::R32G32B32A32_Float, flags);
        auto        grid       = RenderTargetPool::Get(gridDesc);
        auto        blurred    = RenderTargetPool::Get(gridDesc);
        auto        correction = RenderTargetPool::Get(GPUTextureDescription::New2D(width, height, PixelFormat::R32_Float, flags));
        if (!grid || !blurred || !correction)
        {
            RenderTargetPool::Release(grid);
            RenderTargetPool::Release(blurred);
            RenderTargetPool::Release(correction);
            return nullptr;
        }

        struct Data
        {
            int32  Width, Height, TileSize, Bins;
            int32  GridWidth, GridHeight;
            float  HighlightContrast, ShadowContrast;
            float  DetailStrength, MaxCorrectionEV;
            Float2 Padding;
        } data       = {width,
                        height,
                        tileSize,
                        bins,
                        gridWidth,
                        gridHeight,
                        Math::Max(settings.HighlightContrast, 0.0f),
                        Math::Max(settings.ShadowContrast, 0.0f),
                        Math::Max(settings.DetailStrength, 0.0f),
                        Math::Clamp(settings.MaxCorrectionEV, 0.0f, 32.0f),
                        Float2::Zero};
        auto context = renderContext.gpuContext;
        context->ResetRenderTarget();
        // Dispatch may skip a command during pipeline preparation. Empty grids have zero weight;
        // a cleared correction is neutral if the resolve itself cannot run.
        context->Clear(grid->ViewVolume(), Colors::Transparent);
        context->Clear(blurred->ViewVolume(), Colors::Transparent);
        context->Clear(correction->View(), Colors::Transparent);
        m_BuildGrid->SetConstantBuffer(SE_TEXT("data"), &data, sizeof(data));
        m_BuildGrid->SetTexture(SE_TEXT("SceneColor"), pScene->View());
        m_BuildGrid->SetTexture(SE_TEXT("Exposure"), pExposure->View());
        m_BuildGrid->SetTexture(SE_TEXT("GridOutput"), grid->ViewVolume());
        context->Dispatch(*m_BuildGrid, gridWidth, gridHeight, 1);

        m_BlurGrid->SetConstantBuffer(SE_TEXT("data"), &data, sizeof(data));
        m_BlurGrid->SetTexture(SE_TEXT("GridInput"), grid->ViewVolume());
        m_BlurGrid->SetTexture(SE_TEXT("GridOutput"), blurred->ViewVolume());
        context->Dispatch(*m_BlurGrid, (gridWidth + 7) / 8, (gridHeight + 7) / 8, bins);

        m_Resolve->SetConstantBuffer(SE_TEXT("data"), &data, sizeof(data));
        m_Resolve->SetSampler(SE_TEXT("GridSampler"), m_Sampler);
        m_Resolve->SetTexture(SE_TEXT("SceneColor"), pScene->View());
        m_Resolve->SetTexture(SE_TEXT("Exposure"), pExposure->View());
        m_Resolve->SetTexture(SE_TEXT("GridInput"), blurred->ViewVolume());
        m_Resolve->SetTexture(SE_TEXT("CorrectionOutput"), correction->View());
        context->Dispatch(*m_Resolve, (width + 7) / 8, (height + 7) / 8, 1);
        RenderTargetPool::Release(grid);
        RenderTargetPool::Release(blurred);
        return correction;
    }
} // namespace SE
