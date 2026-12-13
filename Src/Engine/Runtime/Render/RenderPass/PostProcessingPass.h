#pragma once

#include <Runtime/Core/Math/Vector2.h>
#include <Runtime/Core/Math/Vector3.h>
#include <Runtime/Core/Math/Vector4.h>
#include <Runtime/Graphics/Base/GPUPipelineState.h>
#include <Runtime/Graphics/Base/VertexFactoryLayout.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RendererPass.h>
#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    class GPUTexture;
    class GPUSampler;
    class Texture;
    struct LensFlareSettings;
    struct PostProcessSettings;

    class PostProcessingPass : public RendererPass<PostProcessingPass>
    {
    public:
        String ToString() const override;
        bool   Init() override;
        void   Dispose() override;

        /// Queue the view's HDR processing and SDR transform. Input and output are borrowed
        /// through submission. A missing required display resource copies the original input.
        void Render(RenderContext& renderContext, GPUTexture* pInput, GPUTexture* pOutput);

    protected:
        bool SetupResources() override;

    private:
        enum LensProgram
        {
            Threshold,
            Downsample,
            Upsample,
            LensProgramCount
        };

        enum FlareProgram
        {
            Bokeh,
            Reflections,
            FlareProgramCount
        };

        struct FilterData
        {
            Float2 TexelSize;
            float  Threshold;
            float  SoftKnee;
            float  Scatter;
            float  Padding;
            Int2   OutputSize;
        };

        struct BokehData
        {
            Float2 TexelSize;
            float  KernelSize;
            float  Threshold;
            Int2   InputSize;
            float  InverseArea;
            int32  UseShape;
        };

        struct FlareData
        {
            Float4 Tint;
            Float4 Tints[8];
        };

        struct CompositeData
        {
            Float3 BloomTint;
            float  BloomIntensity;
            Float3 VignetteTint;
            float  VignetteIntensity;
            Float2 DirtUVScale;
            float  DirtIntensity;
            float  FlareIntensity;
            float  InputAspect;
            float  VignetteSmoothness;
            float  VignetteRoundness;
            float  ChromaticIntensity;
            float  ChromaticStartRadius;
            float  UseLocalEV;
            float  GrainAmount;
            float  GrainTime;
            Float2 InputSize;
            float  GrainParticleSize;
            float  OutputDithering;
        };

        void        OnShaderReloading(Asset* pAsset);
        void        OnLensShaderReloading(Asset* pAsset);
        bool        PrepareComposite(bool volumeLUT);
        bool        PrepareLensResources(bool singleFrame);
        GPUTexture* GetLensMask(Texture* pTexture, const Char* pName);
        GPUTexture* FilterLensLight(GPUContext* pContext, LensProgram program, FilterData& data, GPUTexture* pSource, GPUTexture* pAuxiliary, int32 width, int32 height);
        GPUTexture* RenderBloom(GPUContext* pContext, GPUTexture* pScene, GPUTexture* pExposure, const PostProcessSettings& settings, GPUTexture*& flare);
        GPUTexture* RenderFlare(GPUContext* pContext, GPUTexture* pHighlights, const LensFlareSettings& settings, int32 width, int32 height);

        AssetRef<Shader>       m_Shader;
        AssetRef<Shader>       m_LensShader;
        VertexFactoryLayout    m_FlareLayout;
        GPUPipelineState*      m_CompositeStates[2]               = {};
        ShaderProgramInstance* m_CompositePrograms[2]             = {};
        ShaderProgramInstance* m_LensPrograms[LensProgramCount]   = {};
        GPUPipelineState*      m_FlareStates[FlareProgramCount]   = {};
        ShaderProgramInstance* m_FlarePrograms[FlareProgramCount] = {};
        GPUSampler*            m_LensSampler                      = nullptr;
    };
} // namespace SE
