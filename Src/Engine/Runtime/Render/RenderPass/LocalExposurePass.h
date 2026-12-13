#pragma once

#include <Runtime/Render/RendererPass.h>
#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    struct RenderContext;
    class GPUTexture;
    class GPUSampler;

    class LocalExposurePass : public RendererPass<LocalExposurePass>
    {
    public:
        String ToString() const override;
        void   Dispose() override;

        /// Returns a pooled texture of signed EV corrections, or null for neutral/unavailable settings.
        /// The render thread caller releases it after submitting the final composite.
        GPUTexture* Render(RenderContext& renderContext, GPUTexture* pScene, GPUTexture* pExposure);

    protected:
        bool SetupResources() override;

    private:
        void OnShaderReloading(Asset* pAsset);

        AssetRef<Shader>       m_Shader;
        ShaderProgramInstance* m_BuildGrid = nullptr;
        ShaderProgramInstance* m_BlurGrid  = nullptr;
        ShaderProgramInstance* m_Resolve   = nullptr;
        GPUSampler*            m_Sampler   = nullptr;
    };
} // namespace SE
