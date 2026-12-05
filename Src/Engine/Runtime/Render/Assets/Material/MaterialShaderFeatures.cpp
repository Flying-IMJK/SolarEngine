#include <Runtime/Render/Assets/Material/MaterialShaderFeatures.h>

namespace SE
{
#if SE_EDITOR
    void ForwardShadingFeature::Generate(GeneratorData& data)
    {
        data.Template = SE_TEXT("Features/ForwardShading.slangh");
    }

    void DeferredShadingFeature::Generate(GeneratorData& data)
    {
        data.Template = SE_TEXT("Features/DeferredShading.slangh");
    }

    void TessellationFeature::Generate(GeneratorData& data)
    {
        data.Template = SE_TEXT("Features/Tessellation.slangh");
    }

    void LightmapFeature::Generate(GeneratorData& data)
    {
        data.Template = SE_TEXT("Features/Lightmap.slangh");
    }

    void DistortionFeature::Generate(GeneratorData& data) { data.Template = SE_TEXT("Features/Distortion.slangh"); }

    void MotionVectorsFeature::Generate(GeneratorData& data)
    {
        data.Template = SE_TEXT("Features/MotionVectors.slangh");
    }

#endif
} // namespace SE
