#pragma once

#include <Runtime/Render/RendererPass.h>
#include <Runtime/Render/RenderFeatures/OceanClipmap.h>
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
        static constexpr float MaxWaveAmplitude = 2.0f;

        static constexpr int32 MapSize = 1025;
        static constexpr float MapSpan = MapSize * 0.125f;

        OceanClipmap OceanGrid;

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
