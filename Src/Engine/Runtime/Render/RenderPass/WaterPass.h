#pragma once

#include <Runtime/Render/RendererPass.h>
#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    class GPUConstantBuffer;
    class GPUPipelineState;
    class GPUTexture;
    class ExponentialHeightFogRender;
    class SkyLightRender;
    struct RenderContext;

    class WaterPass final : public RendererPass<WaterPass>
    {
    public:
        // Shared world-space displacement limit for vertex waves and Water culling.
        static constexpr float MaxWaveAmplitude = 0.15f;

        String ToString() const override;
        bool   Init() override;
        void   Dispose() override;

        /// Render thread only. The caller owns both distinct HDR targets and swaps them on true.
        bool Render(RenderContext& renderContext, GPUTexture* pInput, GPUTexture* pOutput, const SkyLightRender& skyLight, ExponentialHeightFogRender& heightFog);

    protected:
        bool SetupResources() override;

    private:
        enum Program { PrepareWater, WaterComposite, ProgramCount };
        AssetRef<Shader>       m_Shader;
        ShaderProgramInstance* m_Programs[ProgramCount]  = {};
        GPUPipelineState*      m_Pipelines[ProgramCount] = {};
        GPUConstantBuffer*     m_WaterViewBuffer         = nullptr;

        void OnShaderReloading(Asset* pAsset);
    };
} // namespace SE
