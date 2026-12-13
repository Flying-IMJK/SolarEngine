#include <Runtime/Render/PostProcessSettings.h>

#include <Runtime/Core/Serialization/Serialization.h>

namespace SE
{
    void ToneMappingSettings::Serialize(SerializeContext& context)
    {
        SERIALIZE_GET_OTHER_OBJ(ToneMappingSettings, context.otherObj);
        SERIALIZE(WhiteTemperature);
        SERIALIZE(WhiteTint);
        SERIALIZE(Mode);
    }

    void ToneMappingSettings::Deserialize(DeserializeContext& context)
    {
        DESERIALIZE(WhiteTemperature);
        DESERIALIZE(WhiteTint);
        DESERIALIZE(Mode);
    }

	void ColorGradingSettings::BlendWith(ColorGradingSettings& other, float weight)
	{
	}

    void ColorGradingSettings::Serialize(SerializeContext& context)
    {
        SERIALIZE_GET_OTHER_OBJ(ColorGradingSettings, context.otherObj);
        SERIALIZE(ColorSaturation);
        SERIALIZE(ColorContrast);
        SERIALIZE(ColorGamma);
        SERIALIZE(ColorGain);
        SERIALIZE(ColorOffset);
        SERIALIZE(ColorSaturationShadows);
        SERIALIZE(ColorContrastShadows);
        SERIALIZE(ColorGammaShadows);
        SERIALIZE(ColorGainShadows);
        SERIALIZE(ColorOffsetShadows);
        SERIALIZE(ColorSaturationMidtones);
        SERIALIZE(ColorContrastMidtones);
        SERIALIZE(ColorGammaMidtones);
        SERIALIZE(ColorGainMidtones);
        SERIALIZE(ColorOffsetMidtones);
        SERIALIZE(ColorSaturationHighlights);
        SERIALIZE(ColorContrastHighlights);
        SERIALIZE(ColorGammaHighlights);
        SERIALIZE(ColorGainHighlights);
        SERIALIZE(ColorOffsetHighlights);
        SERIALIZE(ShadowsMax);
        SERIALIZE(HighlightsMin);
        if (!other || LutTexture.GetID() != other->LutTexture.GetID())
        {
            context.stream.JKEY("LutTexture");
            context.stream.UUID(LutTexture.GetID());
        }
        SERIALIZE(LutWeight);
    }

    void ColorGradingSettings::Deserialize(DeserializeContext& context)
    {
        DESERIALIZE(ColorSaturation);
        DESERIALIZE(ColorContrast);
        DESERIALIZE(ColorGamma);
        DESERIALIZE(ColorGain);
        DESERIALIZE(ColorOffset);
        DESERIALIZE(ColorSaturationShadows);
        DESERIALIZE(ColorContrastShadows);
        DESERIALIZE(ColorGammaShadows);
        DESERIALIZE(ColorGainShadows);
        DESERIALIZE(ColorOffsetShadows);
        DESERIALIZE(ColorSaturationMidtones);
        DESERIALIZE(ColorContrastMidtones);
        DESERIALIZE(ColorGammaMidtones);
        DESERIALIZE(ColorGainMidtones);
        DESERIALIZE(ColorOffsetMidtones);
        DESERIALIZE(ColorSaturationHighlights);
        DESERIALIZE(ColorContrastHighlights);
        DESERIALIZE(ColorGammaHighlights);
        DESERIALIZE(ColorGainHighlights);
        DESERIALIZE(ColorOffsetHighlights);
        DESERIALIZE(ShadowsMax);
        DESERIALIZE(HighlightsMin);
        DESERIALIZE(LutTexture);
        DESERIALIZE(LutWeight);
    }

    LensFlareTints LensFlareTints::Lerp(const LensFlareTints& start, const LensFlareTints& end, float weight)
    {
        LensFlareTints result;
        result.Tint0 = Float4::Lerp(start.Tint0, end.Tint0, weight);
        result.Tint1 = Float4::Lerp(start.Tint1, end.Tint1, weight);
        result.Tint2 = Float4::Lerp(start.Tint2, end.Tint2, weight);
        result.Tint3 = Float4::Lerp(start.Tint3, end.Tint3, weight);
        result.Tint4 = Float4::Lerp(start.Tint4, end.Tint4, weight);
        result.Tint5 = Float4::Lerp(start.Tint5, end.Tint5, weight);
        result.Tint6 = Float4::Lerp(start.Tint6, end.Tint6, weight);
        result.Tint7 = Float4::Lerp(start.Tint7, end.Tint7, weight);
        return result;
    }

	void PostProcessSettings::BlendWith(PostProcessSettings& other, float weight)
	{
        weight                            = Math::Saturate(weight);
        AutoExposure.ExposureCompensation = Math::Lerp(AutoExposure.ExposureCompensation, other.AutoExposure.ExposureCompensation, weight);
        AutoExposure.MinEV100             = Math::Lerp(AutoExposure.MinEV100, other.AutoExposure.MinEV100, weight);
        AutoExposure.MaxEV100             = Math::Lerp(AutoExposure.MaxEV100, other.AutoExposure.MaxEV100, weight);
        AutoExposure.LowPercentile        = Math::Lerp(AutoExposure.LowPercentile, other.AutoExposure.LowPercentile, weight);
        AutoExposure.HighPercentile       = Math::Lerp(AutoExposure.HighPercentile, other.AutoExposure.HighPercentile, weight);
        AutoExposure.SpeedUp              = Math::Lerp(AutoExposure.SpeedUp, other.AutoExposure.SpeedUp, weight);
        AutoExposure.SpeedDown            = Math::Lerp(AutoExposure.SpeedDown, other.AutoExposure.SpeedDown, weight);

        Bloom.Intensity = Math::Lerp(Bloom.Intensity, other.Bloom.Intensity, weight);
        Bloom.Threshold = Math::Lerp(Bloom.Threshold, other.Bloom.Threshold, weight);
        Bloom.SoftKnee  = Math::Lerp(Bloom.SoftKnee, other.Bloom.SoftKnee, weight);
        Bloom.Scatter   = Math::Lerp(Bloom.Scatter, other.Bloom.Scatter, weight);
        Bloom.Tint      = Float3::Lerp(Bloom.Tint, other.Bloom.Tint, weight);

        Vignette.Intensity  = Math::Lerp(Vignette.Intensity, other.Vignette.Intensity, weight);
        Vignette.Tint       = Float3::Lerp(Vignette.Tint, other.Vignette.Tint, weight);
        Vignette.Smoothness = Math::Lerp(Vignette.Smoothness, other.Vignette.Smoothness, weight);
        Vignette.Roundness  = Math::Lerp(Vignette.Roundness, other.Vignette.Roundness, weight);

        ChromaticAberration.Intensity   = Math::Lerp(ChromaticAberration.Intensity, other.ChromaticAberration.Intensity, weight);
        ChromaticAberration.StartRadius = Math::Lerp(ChromaticAberration.StartRadius, other.ChromaticAberration.StartRadius, weight);

        LensFlare.Intensity     = Math::Lerp(LensFlare.Intensity, other.LensFlare.Intensity, weight);
        LensFlare.Threshold     = Math::Lerp(LensFlare.Threshold, other.LensFlare.Threshold, weight);
        LensFlare.Tint          = Float3::Lerp(LensFlare.Tint, other.LensFlare.Tint, weight);
        LensFlare.BokehSize     = Math::Lerp(LensFlare.BokehSize, other.LensFlare.BokehSize, weight);
        LensFlare.Tints         = LensFlareTints::Lerp(LensFlare.Tints, other.LensFlare.Tints, weight);
        LensFlare.DirtIntensity = Math::Lerp(LensFlare.DirtIntensity, other.LensFlare.DirtIntensity, weight);

        LocalExposure.HighlightContrast = Math::Lerp(LocalExposure.HighlightContrast, other.LocalExposure.HighlightContrast, weight);
        LocalExposure.ShadowContrast    = Math::Lerp(LocalExposure.ShadowContrast, other.LocalExposure.ShadowContrast, weight);
        LocalExposure.DetailStrength    = Math::Lerp(LocalExposure.DetailStrength, other.LocalExposure.DetailStrength, weight);
        LocalExposure.SpatialRange      = Math::Lerp(LocalExposure.SpatialRange, other.LocalExposure.SpatialRange, weight);
        LocalExposure.MaxCorrectionEV   = Math::Lerp(LocalExposure.MaxCorrectionEV, other.LocalExposure.MaxCorrectionEV, weight);

        if (weight >= 0.5f)
        {
            LensFlare.BokehShape  = other.LensFlare.BokehShape;
            LensFlare.DirtTexture = other.LensFlare.DirtTexture;
            LocalExposure.Enabled = other.LocalExposure.Enabled;
        }
    }

    bool PostProcessSettings::HasContentLoaded() const
	{
        if (LensFlare.BokehShape.GetID().IsValid())
        {
            const auto shape = LensFlare.BokehShape.Get();
            if (!shape || !shape->IsLoaded() || shape->GetResidentMipLevels() == 0)
                return false;
        }
        if (!LensFlare.DirtTexture.GetID().IsValid())
            return true;
        const auto texture = LensFlare.DirtTexture.Get();
        return texture && texture->IsLoaded() && texture->GetResidentMipLevels() > 0;
	}

	void PostProcessSettings::Serialize(SerializeContext& context)
	{
        SERIALIZE_GET_OTHER_OBJ(PostProcessSettings, context.otherObj);
        SERIALIZE(ToneMapping);
        SERIALIZE(ColorGrading);
        context.stream.JKEY("AutoExposure");
        context.stream.StartObject();
        SERIALIZE_MEMBER(ExposureCompensation, AutoExposure.ExposureCompensation);
        SERIALIZE_MEMBER(MinEV100, AutoExposure.MinEV100);
        SERIALIZE_MEMBER(MaxEV100, AutoExposure.MaxEV100);
        SERIALIZE_MEMBER(LowPercentile, AutoExposure.LowPercentile);
        SERIALIZE_MEMBER(HighPercentile, AutoExposure.HighPercentile);
        SERIALIZE_MEMBER(SpeedUp, AutoExposure.SpeedUp);
        SERIALIZE_MEMBER(SpeedDown, AutoExposure.SpeedDown);
        context.stream.EndObject();

        context.stream.JKEY("Bloom");
        context.stream.StartObject();
        SERIALIZE_MEMBER(Intensity, Bloom.Intensity);
        SERIALIZE_MEMBER(Threshold, Bloom.Threshold);
        SERIALIZE_MEMBER(SoftKnee, Bloom.SoftKnee);
        SERIALIZE_MEMBER(Scatter, Bloom.Scatter);
        SERIALIZE_MEMBER(Tint, Bloom.Tint);
        context.stream.EndObject();

        context.stream.JKEY("Vignette");
        context.stream.StartObject();
        SERIALIZE_MEMBER(Intensity, Vignette.Intensity);
        SERIALIZE_MEMBER(Tint, Vignette.Tint);
        SERIALIZE_MEMBER(Smoothness, Vignette.Smoothness);
        SERIALIZE_MEMBER(Roundness, Vignette.Roundness);
        context.stream.EndObject();

        context.stream.JKEY("ChromaticAberration");
        context.stream.StartObject();
        SERIALIZE_MEMBER(Intensity, ChromaticAberration.Intensity);
        SERIALIZE_MEMBER(StartRadius, ChromaticAberration.StartRadius);
        context.stream.EndObject();

        context.stream.JKEY("LensFlare");
        context.stream.StartObject();
        SERIALIZE_MEMBER(Intensity, LensFlare.Intensity);
        SERIALIZE_MEMBER(Threshold, LensFlare.Threshold);
        SERIALIZE_MEMBER(Tint, LensFlare.Tint);
        SERIALIZE_MEMBER(BokehSize, LensFlare.BokehSize);
        if (!other || LensFlare.BokehShape.GetID() != other->LensFlare.BokehShape.GetID())
        {
            context.stream.JKEY("BokehShape");
            context.stream.UUID(LensFlare.BokehShape.GetID());
        }
        context.stream.JKEY("Tints");
        context.stream.StartObject();
        SERIALIZE_MEMBER(Tint0, LensFlare.Tints.Tint0);
        SERIALIZE_MEMBER(Tint1, LensFlare.Tints.Tint1);
        SERIALIZE_MEMBER(Tint2, LensFlare.Tints.Tint2);
        SERIALIZE_MEMBER(Tint3, LensFlare.Tints.Tint3);
        SERIALIZE_MEMBER(Tint4, LensFlare.Tints.Tint4);
        SERIALIZE_MEMBER(Tint5, LensFlare.Tints.Tint5);
        SERIALIZE_MEMBER(Tint6, LensFlare.Tints.Tint6);
        SERIALIZE_MEMBER(Tint7, LensFlare.Tints.Tint7);
        context.stream.EndObject();
        SERIALIZE_MEMBER(DirtIntensity, LensFlare.DirtIntensity);
        if (!other || LensFlare.DirtTexture.GetID() != other->LensFlare.DirtTexture.GetID())
        {
            context.stream.JKEY("DirtTexture");
            context.stream.UUID(LensFlare.DirtTexture.GetID());
        }
        context.stream.EndObject();

        context.stream.JKEY("LocalExposure");
        context.stream.StartObject();
        SERIALIZE_MEMBER(Enabled, LocalExposure.Enabled);
        SERIALIZE_MEMBER(HighlightContrast, LocalExposure.HighlightContrast);
        SERIALIZE_MEMBER(ShadowContrast, LocalExposure.ShadowContrast);
        SERIALIZE_MEMBER(DetailStrength, LocalExposure.DetailStrength);
        SERIALIZE_MEMBER(SpatialRange, LocalExposure.SpatialRange);
        SERIALIZE_MEMBER(MaxCorrectionEV, LocalExposure.MaxCorrectionEV);
        context.stream.EndObject();
    }

    void PostProcessSettings::Deserialize(DeserializeContext& context)
	{
        DESERIALIZE(ToneMapping);
        DESERIALIZE(ColorGrading);
        const auto exposure = SERIALIZE_FIND_MEMBER(context.stream, "AutoExposure");
        if (exposure != context.stream->MemberEnd() && exposure->value.IsObject())
        {
            DeserializeContext::StreamScope scope(context, exposure->value);
            DESERIALIZE_MEMBER(ExposureCompensation, AutoExposure.ExposureCompensation);
            DESERIALIZE_MEMBER(MinEV100, AutoExposure.MinEV100);
            DESERIALIZE_MEMBER(MaxEV100, AutoExposure.MaxEV100);
            DESERIALIZE_MEMBER(LowPercentile, AutoExposure.LowPercentile);
            DESERIALIZE_MEMBER(HighPercentile, AutoExposure.HighPercentile);
            DESERIALIZE_MEMBER(SpeedUp, AutoExposure.SpeedUp);
            DESERIALIZE_MEMBER(SpeedDown, AutoExposure.SpeedDown);
        }

        const auto bloom = SERIALIZE_FIND_MEMBER(context.stream, "Bloom");
        if (bloom != context.stream->MemberEnd() && bloom->value.IsObject())
        {
            DeserializeContext::StreamScope scope(context, bloom->value);
            DESERIALIZE_MEMBER(Intensity, Bloom.Intensity);
            DESERIALIZE_MEMBER(Threshold, Bloom.Threshold);
            DESERIALIZE_MEMBER(SoftKnee, Bloom.SoftKnee);
            DESERIALIZE_MEMBER(Scatter, Bloom.Scatter);
            DESERIALIZE_MEMBER(Tint, Bloom.Tint);
        }

        const auto vignette = SERIALIZE_FIND_MEMBER(context.stream, "Vignette");
        if (vignette != context.stream->MemberEnd() && vignette->value.IsObject())
        {
            DeserializeContext::StreamScope scope(context, vignette->value);
            DESERIALIZE_MEMBER(Intensity, Vignette.Intensity);
            DESERIALIZE_MEMBER(Tint, Vignette.Tint);
            DESERIALIZE_MEMBER(Smoothness, Vignette.Smoothness);
            DESERIALIZE_MEMBER(Roundness, Vignette.Roundness);
        }

        const auto chromaticAberration = SERIALIZE_FIND_MEMBER(context.stream, "ChromaticAberration");
        if (chromaticAberration != context.stream->MemberEnd() && chromaticAberration->value.IsObject())
        {
            DeserializeContext::StreamScope scope(context, chromaticAberration->value);
            DESERIALIZE_MEMBER(Intensity, ChromaticAberration.Intensity);
            DESERIALIZE_MEMBER(StartRadius, ChromaticAberration.StartRadius);
        }

        const auto lensFlare = SERIALIZE_FIND_MEMBER(context.stream, "LensFlare");
        if (lensFlare != context.stream->MemberEnd() && lensFlare->value.IsObject())
        {
            DeserializeContext::StreamScope scope(context, lensFlare->value);
            DESERIALIZE_MEMBER(Intensity, LensFlare.Intensity);
            DESERIALIZE_MEMBER(Threshold, LensFlare.Threshold);
            DESERIALIZE_MEMBER(Tint, LensFlare.Tint);
            DESERIALIZE_MEMBER(BokehSize, LensFlare.BokehSize);
            DESERIALIZE_MEMBER(BokehShape, LensFlare.BokehShape);
            const auto tints = SERIALIZE_FIND_MEMBER(context.stream, "Tints");
            if (tints != context.stream->MemberEnd() && tints->value.IsObject())
            {
                DeserializeContext::StreamScope tintScope(context, tints->value);
                DESERIALIZE_MEMBER(Tint0, LensFlare.Tints.Tint0);
                DESERIALIZE_MEMBER(Tint1, LensFlare.Tints.Tint1);
                DESERIALIZE_MEMBER(Tint2, LensFlare.Tints.Tint2);
                DESERIALIZE_MEMBER(Tint3, LensFlare.Tints.Tint3);
                DESERIALIZE_MEMBER(Tint4, LensFlare.Tints.Tint4);
                DESERIALIZE_MEMBER(Tint5, LensFlare.Tints.Tint5);
                DESERIALIZE_MEMBER(Tint6, LensFlare.Tints.Tint6);
                DESERIALIZE_MEMBER(Tint7, LensFlare.Tints.Tint7);
            }
            DESERIALIZE_MEMBER(DirtIntensity, LensFlare.DirtIntensity);
            DESERIALIZE_MEMBER(DirtTexture, LensFlare.DirtTexture);
        }

        const auto localExposure = SERIALIZE_FIND_MEMBER(context.stream, "LocalExposure");
        if (localExposure != context.stream->MemberEnd() && localExposure->value.IsObject())
        {
            DeserializeContext::StreamScope scope(context, localExposure->value);
            DESERIALIZE_MEMBER(Enabled, LocalExposure.Enabled);
            DESERIALIZE_MEMBER(HighlightContrast, LocalExposure.HighlightContrast);
            DESERIALIZE_MEMBER(ShadowContrast, LocalExposure.ShadowContrast);
            DESERIALIZE_MEMBER(DetailStrength, LocalExposure.DetailStrength);
            DESERIALIZE_MEMBER(SpatialRange, LocalExposure.SpatialRange);
            DESERIALIZE_MEMBER(MaxCorrectionEV, LocalExposure.MaxCorrectionEV);
        }
    }
}
