#pragma once

#include <Runtime/Render/RendererPass.h>
#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    struct RenderContext;
    class GPUTexture;
    class GPUTextureView;
    class GPUPipelineState;

    enum class SSRSurface : uint8
    {
        Opaque,
        Water
    };

    class SSRPass final : public RendererPass<SSRPass>
    {
    public:
        String ToString() const override;
        bool   Init() override;
        void   Dispose() override;

        /// Render thread only. Borrow the result until the next trace or resize of this view.
        /// Returns null if no trace was submitted. Misses write zero to the result.
        GPUTextureView* Render(RenderContext& context, GPUTexture* pSceneColor, SSRSurface surface);

    protected:
        bool SetupResources() override;

    private:
        void OnShaderReloading(Asset* pAsset);

        AssetRef<Shader>       m_Shader;
        ShaderProgramInstance* m_Program  = nullptr;
        GPUPipelineState*      m_Pipeline = nullptr;
    };
} // namespace SE
