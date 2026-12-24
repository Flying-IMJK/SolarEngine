#pragma once

#include "Runtime/Render/RendererPass.h"
#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    class GPUPipelineState;
    class GPUTextureView;
    struct RenderContext;

    /// Pipeline-owned, render-thread-only height fog. Programs are released before shader reload.
    class ExponentialHeightFogPass : public RendererPass<ExponentialHeightFogPass>
    {
    public:
        ~ExponentialHeightFogPass() override;

        /// Blends into an existing HDR target without reading its color or writing scene depth.
        /// Skips absent fog and unavailable draw resources; atmosphere data must belong to this view.
        /// Returns the borrowed atmosphere LUT for other air segments in this view, or null.
        GPUTextureView* Render(RenderContext& renderContext, GPUTextureView* pOutput);

        /// Bind the same air integral to a refracted ray on the render thread. Returns false for inactive fog.
        bool BindAirSegment(const RenderContext& renderContext, ShaderProgramInstance& program, GPUTextureView* pAtmosphere) const;

    private:
        bool SetupResources(bool useAtmosphere);
        void OnShaderReloading(Asset* pAsset);

        AssetRef<Shader>       m_Shader;
        GPUPipelineState*      m_Pipelines[2] = {};
        ShaderProgramInstance* m_Programs[2]  = {};
    };
} // namespace SE
