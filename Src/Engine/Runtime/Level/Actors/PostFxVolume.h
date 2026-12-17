#pragma once

#include <Runtime/Level/Actor.h>
#include <Runtime/Render/PostProcessSettings.h>

namespace SE
{
    // Each bit identifies a serialized parameter independently of its value.
    SE_ENUM(API(Attributes = "Flags"))
    enum class ToneMappingOverrides : int32
    {
        None = 0,
        WhiteTemperature = 1 << 0,
        WhiteTint = 1 << 1,
        Mode = 1 << 2,
    };
    SE_ENUM_OPERATORS(ToneMappingOverrides);

    SE_ENUM(API(Attributes = "Flags"))
    enum class ColorGradingOverrides : int32
    {
        None = 0,
        ColorSaturation = 1 << 0,
        ColorContrast = 1 << 1,
        ColorGamma = 1 << 2,
        ColorGain = 1 << 3,
        ColorOffset = 1 << 4,
        ColorSaturationShadows = 1 << 5,
        ColorContrastShadows = 1 << 6,
        ColorGammaShadows = 1 << 7,
        ColorGainShadows = 1 << 8,
        ColorOffsetShadows = 1 << 9,
        ColorSaturationMidtones = 1 << 10,
        ColorContrastMidtones = 1 << 11,
        ColorGammaMidtones = 1 << 12,
        ColorGainMidtones = 1 << 13,
        ColorOffsetMidtones = 1 << 14,
        ColorSaturationHighlights = 1 << 15,
        ColorContrastHighlights = 1 << 16,
        ColorGammaHighlights = 1 << 17,
        ColorGainHighlights = 1 << 18,
        ColorOffsetHighlights = 1 << 19,
        ShadowsMax = 1 << 20,
        HighlightsMin = 1 << 21,
        LutTexture = 1 << 22,
        LutWeight = 1 << 23,
    };
    SE_ENUM_OPERATORS(ColorGradingOverrides);

    SE_ENUM(API(Attributes = "Flags"))
    enum class AutoExposureOverrides : int32
    {
        None = 0,
        ExposureCompensation = 1 << 0,
        MinEV100 = 1 << 1,
        MaxEV100 = 1 << 2,
        LowPercentile = 1 << 3,
        HighPercentile = 1 << 4,
        SpeedUp = 1 << 5,
        SpeedDown = 1 << 6,
    };
    SE_ENUM_OPERATORS(AutoExposureOverrides);

    SE_ENUM(API(Attributes = "Flags"))
    enum class BloomOverrides : int32
    {
        None = 0,
        Intensity = 1 << 0,
        Threshold = 1 << 1,
        SoftKnee = 1 << 2,
        Scatter = 1 << 3,
        Tint = 1 << 4,
    };
    SE_ENUM_OPERATORS(BloomOverrides);

    SE_ENUM(API(Attributes = "Flags"))
    enum class VignetteOverrides : int32
    {
        None = 0,
        Intensity = 1 << 0,
        Tint = 1 << 1,
        Smoothness = 1 << 2,
        Roundness = 1 << 3,
    };
    SE_ENUM_OPERATORS(VignetteOverrides);

    SE_ENUM(API(Attributes = "Flags"))
    enum class ChromaticAberrationOverrides : int32
    {
        None = 0,
        Intensity = 1 << 0,
        StartRadius = 1 << 1,
    };
    SE_ENUM_OPERATORS(ChromaticAberrationOverrides);

    SE_ENUM(API(Attributes = "Flags"))
    enum class LensFlareOverrides : int32
    {
        None = 0,
        Intensity = 1 << 0,
        Threshold = 1 << 1,
        DirtIntensity = 1 << 6,
        DirtTexture = 1 << 7,
        Tint = 1 << 8,
        BokehSize = 1 << 9,
        BokehShape = 1 << 10,
        Tints = 1 << 11,
    };
    SE_ENUM_OPERATORS(LensFlareOverrides);

    SE_ENUM(API(Attributes = "Flags"))
    enum class LocalExposureOverrides : int32
    {
        None = 0,
        Enabled = 1 << 0,
        HighlightContrast = 1 << 1,
        ShadowContrast = 1 << 2,
        DetailStrength = 1 << 3,
        SpatialRange = 1 << 4,
        MaxCorrectionEV = 1 << 5,
    };
    SE_ENUM_OPERATORS(LocalExposureOverrides);

    SE_CLASS(Reflect, API(Attributes = "CreateMenus(\"Rendering/Post Process Volume\")"))
    class SE_API_RUNTIME PostFxVolume : public RenderActor
    {
        SCRIPTING_TYPE(PostFxVolume);
        SE_DEFINE_CLASS(PostFxVolume, RenderActor);

    public:
        SE_FUNCTION(API(Prop, Attributes = "EditorDisplay(\"Volume\"), EditorOrder(0)"))
        bool GetIsUnbound() const { return m_IsUnbound; }

        SE_FUNCTION(API(Prop))
        void SetIsUnbound(bool value);

        /// Full local box dimensions before the actor's scale is applied.
        SE_FUNCTION(API(Prop, Attributes = "EditorDisplay(\"Volume\"), EditorOrder(1), VisibleIf(nameof(IsUnbound), true), Limit(0)"))
        Float3 GetBoxSize() const { return m_BoxSize; }

        SE_FUNCTION(API(Prop))
        void SetBoxSize(const Float3& value);

        /// Distance inward from the box faces over which the volume reaches full weight.
        SE_FIELD(API(Attributes = "EditorDisplay(\"Volume\"), EditorOrder(2), VisibleIf(nameof(IsUnbound), true), Limit(0)"))
        float BlendRadius = 10.0f;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Volume\"), EditorOrder(3), Limit(0, 1, 0.01f)"))
        float BlendWeight = 1.0f;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Volume\"), EditorOrder(4)"))
        int32 Priority = 0;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Post Processing\")"))
        PostProcessSettings Settings;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Parameter Overrides\", \"Tone Mapping\")"))
        ToneMappingOverrides ToneMappingOverride = ToneMappingOverrides::None;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Parameter Overrides\", \"Color Grading\")"))
        ColorGradingOverrides ColorGradingOverride = ColorGradingOverrides::None;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Parameter Overrides\", \"Auto Exposure\")"))
        AutoExposureOverrides AutoExposureOverride = AutoExposureOverrides::None;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Parameter Overrides\", \"Bloom\")"))
        BloomOverrides BloomOverride = BloomOverrides::None;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Parameter Overrides\", \"Vignette\")"))
        VignetteOverrides VignetteOverride = VignetteOverrides::None;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Parameter Overrides\", \"Chromatic Aberration\")"))
        ChromaticAberrationOverrides ChromaticAberrationOverride = ChromaticAberrationOverrides::None;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Parameter Overrides\", \"Lens Flare\")"))
        LensFlareOverrides LensFlareOverride = LensFlareOverrides::None;

        SE_FIELD(API(Attributes = "EditorDisplay(\"Parameter Overrides\", \"Local Exposure\")"))
        LocalExposureOverrides LocalExposureOverride = LocalExposureOverrides::None;

#if SE_EDITOR
        void OnDebugDraw(ActorDebugDraw& draw) const override;
        void OnDebugDrawSelected(ActorDebugDraw& draw) const override;
#endif

        void Collect(RenderContext& renderContext) const;
        void Blend(PostProcessSettings& result, float weight) const;

        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;
        bool IntersectsItself(const Ray& ray, float& distance, Float3& normal) override;

    protected:
        void OnEnable() override;
        void OnDisable() override;
        void OnTransformChanged() override;

    private:
        bool   m_IsUnbound = false;
        Float3 m_BoxSize = Float3(1000.0f);

        OrientedBoundingBox GetWorldBox() const;
        void UpdateBounds();
    };
} // namespace SE
