#include <Runtime/Render/RenderPass/SSRPass.h>

#include <Runtime/Core/Profiler/Profiler.h>
#include <Runtime/Graphics/Base/GPUPipelineState.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/Shaders/ShaderProgramInstance.h>
#include <Runtime/Render/RenderBuffers.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RenderPass/GBufferPass.h>
#include <Runtime/Resource/AssetContent.h>

namespace SE
{
    String SSRPass::ToString() const { return SE_TEXT("SSR"); }

    bool SSRPass::Init()
    {
        m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/SSR"));
        if (!m_Shader)
        {
            return false;
        }
        m_Shader->OnReloadingEvent.Bind<SSRPass, &SSRPass::OnShaderReloading>(this);
        return true;
    }

    void SSRPass::OnShaderReloading(Asset* pAsset)
    {
        DeleteObjectSafe(m_Pipeline);
        DeleteObjectSafe(m_Program);
        InvalidateResources();
    }

    void SSRPass::Dispose()
    {
        if (m_Shader)
        {
            m_Shader->OnReloadingEvent.Unbind<SSRPass, &SSRPass::OnShaderReloading>(this);
        }
        OnShaderReloading(nullptr);
        m_Shader = nullptr;
        RendererPass<SSRPass>::Dispose();
    }

    bool SSRPass::SetupResources()
    {
        if (!m_Shader || !m_Shader->IsLoaded())
        {
            return false;
        }
        GPUShaderProgram* program = nullptr;
        if (!m_Shader->SelectProgram(SE_TEXT("Trace"), {}, program))
        {
            return false;
        }
        m_Program  = New<ShaderProgramInstance>();
        m_Pipeline = GPUDevice::instance->CreatePipelineState();
        if (!m_Pipeline || !m_Program->Initialize(program) || !m_Pipeline->Init(GPUPipelineState::Description::DefaultFullscreenTriangle, program))
        {
            DeleteObjectSafe(m_Pipeline);
            DeleteObjectSafe(m_Program);
            return false;
        }
        return true;
    }

    GPUTextureView* SSRPass::Render(RenderContext& context, GPUTexture* pSceneColor, SSRSurface surface)
    {
        auto buffers = context.buffers;
        if (!buffers->HZBSubmitted || !buffers->SSR->IsAllocated() || CheckIfSkipPass())
        {
            return nullptr;
        }

        PROFILE_GPU_CPU("SSR");
        struct SSRViewData
        {
            GBufferData GBuffer;
            Matrix      ViewProjection;
            Float3      ViewDirection;
            uint32      IsOrthographic;
            Float2      HZBScale;
            float       LastMip;
            uint32      Surface;
        } data = {};
        auto hzb = buffers->HZB;
        GBufferPass::SetInputs(context.view, data.GBuffer);
        data.ViewProjection = context.view.ViewProjection();
        data.ViewDirection  = context.view.Direction;
        data.IsOrthographic = context.view.IsOrthographicProjection();
        data.HZBScale       = Float2(0.5f * data.GBuffer.ScreenSize.X / hzb->Width(), 0.5f * data.GBuffer.ScreenSize.Y / hzb->Height());
        data.LastMip        = static_cast<float>(hzb->MipLevels() - 1);
        data.Surface        = static_cast<uint32>(surface);

        auto gpu = context.gpuContext;
        gpu->ResetRenderTarget();
        m_Program->SetConstantBuffer(SE_TEXT("SSRView"), &data, sizeof(data));
        m_Program->SetTexture(SE_TEXT("SceneColor"), pSceneColor->View());
        m_Program->SetTexture(SE_TEXT("Depth"), buffers->DepthBuffer->View());
        m_Program->SetTexture(SE_TEXT("GBuffer1"), buffers->GBuffer1->View());
        m_Program->SetTexture(SE_TEXT("GBuffer2"), buffers->GBuffer2->View());
        m_Program->SetTexture(SE_TEXT("FurthestHZB"), hzb->View());

        auto result = buffers->SSR->View();
        gpu->SetRenderTarget(result);
        gpu->SetState(m_Pipeline);
        gpu->DrawFullscreenTriangle(m_Program);
        gpu->ResetRenderTarget();
        m_Program->SetTexture(SE_TEXT("SceneColor"), nullptr);
        return result;
    }
} // namespace SE
