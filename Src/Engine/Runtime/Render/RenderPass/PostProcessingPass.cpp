#include <Runtime/Render/RenderPass/PostProcessingPass.h>

#include <Runtime/Core/Profiler/Profiler.h>
#include <Runtime/Graphics/Base/GPULimits.h>
#include <Runtime/Graphics/Base/RenderGeometry.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/RenderTargetPool.h>
#include <Runtime/Graphics/Textures/GPUSampler.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Render/RenderPass/AutoExposurePass.h>
#include <Runtime/Render/RenderPass/ColorGradingPass.h>
#include <Runtime/Render/RenderPass/LocalExposurePass.h>
#include <Runtime/Utilities/Time.h>

namespace SE
{
    String PostProcessingPass::ToString() const { return SE_TEXT("PostProcessingPass"); }

    bool PostProcessingPass::Init()
    {
        m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/PostProcess/PostProcessing"));
        if (!m_Shader)
        {
            return false;
        }
        m_Shader->OnReloadingEvent.Bind<PostProcessingPass, &PostProcessingPass::OnShaderReloading>(this);
        return true;
    }

    void PostProcessingPass::OnShaderReloading(Asset* pAsset)
    {
        for (int32 i = 0; i < ARRAY_SIZE(m_CompositeStates); ++i)
        {
            DeleteObjectSafe(m_CompositeStates[i]);
            DeleteObjectSafe(m_CompositePrograms[i]);
        }
        InvalidateResources();
    }

    void PostProcessingPass::OnLensShaderReloading(Asset* pAsset)
    {
        for (int32 i = 0; i < FlareProgramCount; ++i)
        {
            DeleteObjectSafe(m_FlareStates[i]);
            DeleteObjectSafe(m_FlarePrograms[i]);
        }
        for (auto& program : m_LensPrograms)
            DeleteObjectSafe(program);
    }

    void PostProcessingPass::Dispose()
    {
        if (m_Shader)
        {
            m_Shader->OnReloadingEvent.Unbind<PostProcessingPass, &PostProcessingPass::OnShaderReloading>(this);
        }
        if (m_LensShader)
        {
            m_LensShader->OnReloadingEvent.Unbind<PostProcessingPass, &PostProcessingPass::OnLensShaderReloading>(this);
        }
        OnLensShaderReloading(nullptr);
        DeleteObjectSafe(m_LensSampler);
        m_LensShader = nullptr;
        OnShaderReloading(nullptr);
        m_Shader = nullptr;
        RendererPass::Dispose();
    }

    bool PostProcessingPass::SetupResources() { return m_Shader && m_Shader->WaitForLoaded(); }

    bool PostProcessingPass::PrepareComposite(bool volumeLUT)
    {
        auto& state    = m_CompositeStates[volumeLUT];
        auto& instance = m_CompositePrograms[volumeLUT];
        if (state && state->IsValid())
        {
            return true;
        }

        ShaderVariants variants;
        if (volumeLUT)
        {
            variants.Add(ShaderVariant(SE_TEXT("LUT_MODE"), SE_TEXT("USE_3D_LUT")));
        }
        GPUShaderProgram* selected = nullptr;
        if (!m_Shader->SelectProgram(SE_TEXT("Composite"), variants, selected))
        {
            return false;
        }
        if (!state)
        {
            state = GPUDevice::instance->CreatePipelineState();
        }
        if (!instance)
        {
            instance = New<ShaderProgramInstance>();
        }
        if (!state || !instance->Initialize(selected) || !state->Init(GPUPipelineState::Description::DefaultFullscreenTriangle, selected))
        {
            LOG_ERROR("Render", "Cannot prepare the post processing composite.");
            DeleteObjectSafe(state);
            DeleteObjectSafe(instance);
            return false;
        }
        return true;
    }

    bool PostProcessingPass::PrepareLensResources(bool singleFrame)
    {
        if (!m_LensShader)
        {
            m_LensShader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/PostProcess/LensEffects"));
            if (!m_LensShader)
            {
                LOG_ERROR("Render", "Cannot load the lens effects shader.");
                return false;
            }
            m_LensShader->OnReloadingEvent.Bind<PostProcessingPass, &PostProcessingPass::OnLensShaderReloading>(this);
        }
        if (!m_LensShader->IsLoaded() && (!singleFrame || !m_LensShader->WaitForLoaded()))
        {
            return false;
        }
        if (!m_LensSampler)
        {
            m_LensSampler = GPUDevice::instance->CreateSampler();
            if (!m_LensSampler || !m_LensSampler->Init(GPUSamplerDescription::New(GPUSamplerFilter::Bilinear, GPUSamplerAddressMode::Clamp)))
            {
                DeleteObjectSafe(m_LensSampler);
                return false;
            }
        }

        return true;
    }

    GPUTexture* PostProcessingPass::GetLensMask(Texture* pTexture, const Char* pName)
    {
        if (!pTexture || pTexture->GetResidentMipLevels() == 0)
            return nullptr;
        auto gpu = pTexture->GetTexture();
        if (!gpu || !gpu->IsAllocated())
            return nullptr;

        if (!gpu->IsShaderResource() || gpu->IsSRGB() || gpu->IsVolume() || gpu->IsArray() || gpu->IsCubeMap() || gpu->IsMultiSample() ||
            !EnumHasAnyFlags(GPUDevice::instance->GetPixelFormatFeatures(gpu->Format()).Support, FormatSupport::ShaderSample))
        {
            LOG_ERROR("Render", "{0} requires a filterable linear 2D mask with sRGB decoding disabled.", pName);
            return nullptr;
        }
        return gpu;
    }

    GPUTexture* PostProcessingPass::FilterLensLight(GPUContext* pContext, LensProgram program, FilterData& data, GPUTexture* pSource, GPUTexture* pAuxiliary, int32 width, int32 height)
    {
        auto& instance = m_LensPrograms[program];
        if (!instance)
        {
            const Char* names[] = {SE_TEXT("Threshold"), SE_TEXT("Downsample"), SE_TEXT("Upsample")};
            instance            = New<ShaderProgramInstance>();
            if (!m_LensShader->SelectProgram(names[program], {}, instance))
            {
                LOG_ERROR("Render", "Cannot prepare lens effects program {0}.", names[program]);
                DeleteObjectSafe(instance);
                return nullptr;
            }
        }
        const auto flags  = GPUTextureFlags::ShaderResource | GPUTextureFlags::UnorderedAccess;
        auto       output = RenderTargetPool::Get(GPUTextureDescription::New2D(width, height, PixelFormat::R32G32B32A32_Float, flags));
        if (!output)
        {
            return nullptr;
        }

        data.TexelSize  = Float2(1.0f / pSource->Width(), 1.0f / pSource->Height());
        data.OutputSize = Int2(width, height);
        instance->SetConstantBuffer(SE_TEXT("filterData"), &data, sizeof(data));
        instance->SetTexture(SE_TEXT("Input0"), pSource->View());
        instance->SetTexture(SE_TEXT("FilterOutput"), output->View());
        if (program == Threshold)
        {
            instance->SetTexture(SE_TEXT("AutoExposure"), pAuxiliary->View());
        }
        else
        {
            instance->SetSampler(SE_TEXT("LensSampler"), m_LensSampler);
        }
        if (program == Upsample)
        {
            instance->SetTexture(SE_TEXT("FineLevel"), pAuxiliary->View());
        }

        // Dispatch is void. If pipeline preparation skips an optional write, its contribution is zero.
        pContext->Clear(output->View(), Colors::Transparent);
        pContext->Dispatch(*instance, (width + 7) / 8, (height + 7) / 8, 1);
        return output;
    }

    GPUTexture* PostProcessingPass::RenderBloom(GPUContext* pContext, GPUTexture* pScene, GPUTexture* pExposure, const PostProcessSettings& settings, GPUTexture*& flare)
    {
        PROFILE_GPU_CPU("Bloom");
        flare                  = nullptr;
        const auto& lens       = settings.LensFlare;
        const bool renderFlare = lens.Intensity > 0.0f && lens.BokehSize > 0.0f && lens.Tint.MaxValue() > 0.0f;

        FilterData  data      = {};
        data.Threshold        = Math::Max(settings.Bloom.Threshold, 0.0f);
        data.SoftKnee         = Math::Max(settings.Bloom.SoftKnee, 0.0f);
        data.Scatter          = Math::Saturate(settings.Bloom.Scatter);
        int32       width     = (pScene->Width() + 1) / 2;
        int32       height    = (pScene->Height() + 1) / 2;
        GPUTexture* levels[6] = {};
        levels[0]             = FilterLensLight(pContext, Threshold, data, pScene, pExposure, width, height);
        if (!levels[0])
        {
            return nullptr;
        }

        int32 count = 1;
        while (count < ARRAY_SIZE(levels) && (width > 1 || height > 1) && (data.Scatter > 0.0f || (renderFlare && count == 1)))
        {
            width         = (width + 1) / 2;
            height        = (height + 1) / 2;
            levels[count] = FilterLensLight(pContext, Downsample, data, levels[count - 1], nullptr, width, height);
            if (!levels[count])
            {
                for (int32 i = 0; i < count; ++i)
                {
                    RenderTargetPool::Release(levels[i]);
                }
                return nullptr;
            }
            ++count;
        }

        // Scatter from the quarter-resolution level before the bloom upsample releases it.
        if (renderFlare)
        {
            flare = RenderFlare(pContext, levels[count > 1 ? 1 : 0], lens, levels[0]->Width(), levels[0]->Height());
        }
        if (data.Scatter == 0.0f)
        {
            RenderTargetPool::Release(levels[1]);
            return levels[0];
        }

        auto result = levels[count - 1];
        for (int32 i = count - 2; i >= 0; --i)
        {
            auto fine     = levels[i];
            auto combined = result ? FilterLensLight(pContext, Upsample, data, result, fine, fine->Width(), fine->Height()) : nullptr;
            RenderTargetPool::Release(result);
            RenderTargetPool::Release(fine);
            result = combined;
        }
        return result;
    }

    GPUTexture* PostProcessingPass::RenderFlare(GPUContext* pContext, GPUTexture* pHighlights, const LensFlareSettings& settings, int32 width, int32 height)
    {
        PROFILE_GPU_CPU("Lens Flare");
        const Char* names[] = {SE_TEXT("Bokeh"), SE_TEXT("Reflections")};
        for (int32 i = 0; i < FlareProgramCount; ++i)
        {
            auto& state   = m_FlareStates[i];
            auto& program = m_FlarePrograms[i];
            if (state && state->IsValid())
                continue;

            auto desc                            = GPUPipelineState::Description::DefaultFullscreenTriangle;
            desc.BlendMode                       = BlendingMode::Additive;
            desc.BlendMode.SrcBlend              = BlendingMode::Blend::One;
            desc.BlendMode.RenderTargetWriteMask = BlendingMode::ColorWrite::RGB;
            if (!state)
                state = GPUDevice::instance->CreatePipelineState();
            if (!program)
                program = New<ShaderProgramInstance>();
            if (!state || !program || !m_LensShader->SelectProgram(names[i], {}, program) || !state->Init(desc, program->GetProgram()))
            {
                LOG_ERROR("Render", "Cannot prepare lens flare program {0}.", names[i]);
                DeleteObjectSafe(state);
                DeleteObjectSafe(program);
                return nullptr;
            }
        }

        // Both draws build their quads from vertex and instance IDs, without mesh buffers.
        if (!m_FlareLayout.IsValid() && !VertexFactoryLayout::Create({}, {}, m_FlareLayout))
            return nullptr;
        RenderGeometry geometry;
        geometry.Layout = &m_FlareLayout;

        auto        shape       = GetLensMask(settings.BokehShape.Get(), SE_TEXT("Lens flare aperture"));
        const int32 inputWidth  = pHighlights->Width();
        const int32 inputHeight = pHighlights->Height();
        const auto  flags       = GPUTextureFlags::ShaderResource | GPUTextureFlags::RenderTarget;
        auto        bokeh       = RenderTargetPool::Get(GPUTextureDescription::New2D(inputWidth, inputHeight, PixelFormat::R16G16B16A16_Float, flags));
        if (!bokeh)
            return nullptr;

        BokehData scatter   = {};
        scatter.TexelSize   = Float2(1.0f / inputWidth, 1.0f / inputHeight);
        scatter.KernelSize  = settings.BokehSize * 0.01f * inputWidth;
        scatter.Threshold   = Math::Max(settings.Threshold, 0.0f);
        scatter.InputSize   = Int2(inputWidth, inputHeight);
        scatter.InverseArea = 1.0f / Math::Max(1.0f, scatter.KernelSize * scatter.KernelSize);
        scatter.UseShape    = shape ? 1 : 0;

        auto program = m_FlarePrograms[Bokeh];
        program->SetConstantBuffer(SE_TEXT("bokehData"), &scatter, sizeof(scatter));
        program->SetTexture(SE_TEXT("Input0"), pHighlights->View());
        program->SetTexture(SE_TEXT("BokehShape"), shape ? shape->View() : nullptr);
        program->SetSampler(SE_TEXT("LensSampler"), m_LensSampler);
        pContext->Clear(bokeh->View(), Colors::Transparent);
        pContext->SetViewportAndScissors(inputWidth, inputHeight);
        pContext->SetState(m_FlareStates[Bokeh]);
        if (!pContext->BindRenderGeometry(geometry))
        {
            RenderTargetPool::Release(bokeh);
            return nullptr;
        }
        pContext->SetRenderTarget(bokeh->View());
        pContext->DrawInstanced(program, 6, inputWidth * inputHeight);
        pContext->ResetRenderTarget();

        auto output = RenderTargetPool::Get(GPUTextureDescription::New2D(width, height, PixelFormat::R16G16B16A16_Float, flags));
        if (!output)
        {
            RenderTargetPool::Release(bokeh);
            return nullptr;
        }

        // The scatter pass halves the source extent for a guard band. Compensate for its area here.
        const auto&     tints       = settings.Tints;
        const FlareData reflections = {Float4(settings.Tint * 0.25f), {tints.Tint0, tints.Tint1, tints.Tint2, tints.Tint3, tints.Tint4, tints.Tint5, tints.Tint6, tints.Tint7}};
        program = m_FlarePrograms[Reflections];
        program->SetConstantBuffer(SE_TEXT("flareData"), &reflections, sizeof(reflections));
        program->SetTexture(SE_TEXT("Input0"), bokeh->View());
        program->SetSampler(SE_TEXT("LensSampler"), m_LensSampler);
        pContext->Clear(output->View(), Colors::Transparent);
        pContext->SetViewportAndScissors(width, height);
        pContext->SetState(m_FlareStates[Reflections]);
        if (!pContext->BindRenderGeometry(geometry))
        {
            RenderTargetPool::Release(bokeh);
            RenderTargetPool::Release(output);
            return nullptr;
        }
        pContext->SetRenderTarget(output->View());
        pContext->DrawInstanced(program, 6, ARRAY_SIZE(reflections.Tints));
        pContext->ResetRenderTarget();
        RenderTargetPool::Release(bokeh);
        return output;
    }

    void PostProcessingPass::Render(RenderContext& renderContext, GPUTexture* pInput, GPUTexture* pOutput)
    {
        PROFILE_GPU_CPU("Post Processing");
        auto context = renderContext.gpuContext;
        // Meter the unmodified scene once. Exposure history stays owned by the view.
        auto       exposure  = CheckIfSkipPass() ? nullptr : AutoExposurePass::Instance().Render(renderContext, pInput);
        auto       lut       = exposure ? ColorGradingPass::Instance().RenderLUT(renderContext, Colors::Transparent) : nullptr;
        const bool volumeLUT = lut && lut->IsVolume();
        context->ResetRenderTarget();
        if (!lut || !PrepareComposite(volumeLUT))
        {
            context->SetViewportAndScissors(pOutput->Width(), pOutput->Height());
            context->Draw(pOutput, pInput);
            RenderTargetPool::Release(lut);
            return;
        }

        const auto& settings  = renderContext.list->PostSettings;
        auto        localEV   = LocalExposurePass::Instance().Render(renderContext, pInput, exposure);
        const bool  lensReady = settings.Bloom.Intensity > 0.0f && PrepareLensResources(renderContext.view.IsSingleFrame);
        GPUTexture* flare     = nullptr;
        auto        bloom     = lensReady ? RenderBloom(context, pInput, exposure, settings, flare) : nullptr;

        CompositeData data        = {};
        data.InputSize            = Float2(static_cast<float>(pInput->Width()), static_cast<float>(pInput->Height()));
        data.InputAspect          = data.InputSize.X / data.InputSize.Y;
        data.BloomIntensity       = bloom ? settings.Bloom.Intensity : 0.0f;
        data.BloomTint            = settings.Bloom.Tint;
        data.FlareIntensity       = flare ? settings.LensFlare.Intensity * data.BloomIntensity : 0.0f;
        data.VignetteTint         = settings.Vignette.Tint;
        data.VignetteIntensity    = Math::Saturate(settings.Vignette.Intensity);
        data.VignetteRoundness    = Math::Saturate(settings.Vignette.Roundness);
        data.VignetteSmoothness   = Math::Clamp(settings.Vignette.Smoothness, 0.001f, 1.0f);
        data.ChromaticIntensity   = Math::Saturate(settings.ChromaticAberration.Intensity);
        data.ChromaticStartRadius = Math::Saturate(settings.ChromaticAberration.StartRadius);
        data.UseLocalEV           = localEV ? 1.0f : 0.0f;
        data.GrainParticleSize    = 1.0f;
        data.GrainTime            = static_cast<float>(Time::Render.UnscaledTime.GetTotalSeconds());

        GPUTexture* dirt = nullptr;
        if (bloom && settings.LensFlare.DirtIntensity > 0.0f)
        {
            dirt = GetLensMask(settings.LensFlare.DirtTexture.Get(), SE_TEXT("Lens dirt"));
            if (dirt)
            {
                const float aspectRatio = data.InputAspect * dirt->Height() / dirt->Width();
                data.DirtUVScale        = Float2(Math::Min(aspectRatio, 1.0f), Math::Min(1.0f / aspectRatio, 1.0f));
                data.DirtIntensity      = settings.LensFlare.DirtIntensity;
            }
        }

        auto instance = m_CompositePrograms[volumeLUT];
        instance->SetConstantBuffer(SE_TEXT("data"), &data, sizeof(data));
        instance->SetTexture(SE_TEXT("Input0"), pInput->View());
        instance->SetTexture(SE_TEXT("AutoExposure"), exposure->View());
        instance->SetTexture(SE_TEXT("ColorGradingLUT"), lut->IsVolume() ? lut->ViewVolume() : lut->View());
        instance->SetTexture(SE_TEXT("BloomLight"), bloom ? bloom->View() : nullptr);
        instance->SetTexture(SE_TEXT("FlareLight"), flare ? flare->View() : nullptr);
        instance->SetTexture(SE_TEXT("LensDirt"), dirt ? dirt->View() : nullptr);
        instance->SetTexture(SE_TEXT("LocalEV"), localEV ? localEV->View() : nullptr);
        context->SetViewportAndScissors(pOutput->Width(), pOutput->Height());
        context->SetRenderTarget(pOutput->View());
        context->SetState(m_CompositeStates[volumeLUT]);
        context->DrawFullscreenTriangle(instance);
        context->ResetRenderTarget();
        context->FlushState();
        RenderTargetPool::Release(bloom);
        RenderTargetPool::Release(flare);
        RenderTargetPool::Release(localEV);
        RenderTargetPool::Release(lut);
    }
} // namespace SE
