#include <Runtime/Render/RenderPass/HZBPass.h>

#include <Runtime/Core/Profiler/Profiler.h>
#include <Runtime/Graphics/Base/GPULimits.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/Shaders/ShaderProgramInstance.h>
#include <Runtime/Render/RenderBuffers.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Resource/AssetContent.h>

namespace SE
{
    String HZBPass::ToString() const { return SE_TEXT("HZB"); }

    bool HZBPass::Init()
    {
        m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/HZB"));
        if (!m_Shader)
        {
            return false;
        }
        m_Shader->OnReloadingEvent.Bind<HZBPass, &HZBPass::OnShaderReloading>(this);
        return true;
    }

    void HZBPass::OnShaderReloading(Asset* pAsset)
    {
        for (auto& program : m_Programs)
        {
            DeleteObjectSafe(program);
        }
        InvalidateResources();
    }

    void HZBPass::Dispose()
    {
        if (m_Shader)
        {
            m_Shader->OnReloadingEvent.Unbind<HZBPass, &HZBPass::OnShaderReloading>(this);
        }
        OnShaderReloading(nullptr);
        m_Shader = nullptr;
        RendererPass<HZBPass>::Dispose();
    }

    bool HZBPass::SetupResources()
    {
        if (!m_Shader || !m_Shader->IsLoaded())
        {
            return false;
        }
        if (!GPUDevice::instance->GetGPULimits().HasCompute)
        {
            return false;
        }

        const Char* names[] = {SE_TEXT("Build1"), SE_TEXT("Build2"), SE_TEXT("Build3"), SE_TEXT("Build4")};
        for (int32 i = 0; i < ARRAY_SIZE(m_Programs); ++i)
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
            m_Programs[i] = New<ShaderProgramInstance>();
            if (!m_Programs[i]->Initialize(program))
            {
                DeleteObjectSafe(m_Programs[i]);
                return false;
            }
        }
        return true;
    }

    void HZBPass::Render(RenderContext& context)
    {
        if (CheckIfSkipPass())
        {
            return;
        }

        auto hzb = context.buffers->HZB;
        if (!hzb->IsAllocated())
        {
            return;
        }

        PROFILE_GPU_CPU("HZB");
        auto gpu = context.gpuContext;
        gpu->ResetRenderTarget();
        const Char* outputs[] = {SE_TEXT("Output0"), SE_TEXT("Output1"), SE_TEXT("Output2"), SE_TEXT("Output3")};
        GPUTextureView* input = context.buffers->DepthBuffer->View();
        for (int32 mip = 0; mip < hzb->MipLevels(); mip += 4)
        {
            const int32 count   = Math::Min(4, hzb->MipLevels() - mip);
            const int32 width   = Math::Max(1, hzb->Width() >> mip);
            const int32 height  = Math::Max(1, hzb->Height() >> mip);
            auto        program = m_Programs[count - 1];
            program->SetTexture(SE_TEXT("InputDepth"), input);
            for (int32 i = 0; i < count; ++i)
            {
                program->SetTexture(outputs[i], hzb->View(0, mip + i));
            }
            gpu->Dispatch(*program, (width + 7) / 8, (height + 7) / 8, 1);
            // Only the last written subresource becomes the next batch's input.
            input = hzb->View(0, mip + count - 1);
        }
    }
} // namespace SE
