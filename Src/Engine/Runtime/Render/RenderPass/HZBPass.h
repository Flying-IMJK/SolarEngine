#pragma once

#include <Runtime/Render/RendererPass.h>
#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    struct RenderContext;

    class HZBPass final : public RendererPass<HZBPass>
    {
    public:
        String ToString() const override;
        bool   Init() override;
        void   Dispose() override;

        /// Render thread only. True when all opaque depth reductions have been submitted.
        bool Render(RenderContext& context);

    protected:
        bool SetupResources() override;

    private:
        void OnShaderReloading(Asset* pAsset);

        AssetRef<Shader>       m_Shader;
        ShaderProgramInstance* m_Programs[4] = {};
    };
} // namespace SE
