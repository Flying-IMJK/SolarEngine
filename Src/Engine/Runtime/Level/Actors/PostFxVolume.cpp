#include <Runtime/Level/Actors/PostFxVolume.h>

#include <Runtime/Core/Serialization/Serialization.h>
#include <Runtime/Level/Scene/Scene.h>
#include <Runtime/Render/RenderList.h>

namespace SE
{
    PostFxVolume::PostFxVolume(const SpawnParams& params) : RenderActor(params)
    {
        UpdateBounds();
    }

    void PostFxVolume::SetIsUnbound(bool value)
    {
        m_IsUnbound = value;
        UpdateBounds();
    }

    void PostFxVolume::SetBoxSize(const Float3& value)
    {
        if (value.IsNanOrInfinity())
            return;
        m_BoxSize = Float3::Max(value, Float3::Zero);
        UpdateBounds();
    }

    OrientedBoundingBox PostFxVolume::GetWorldBox() const
    {
        // Keep scale in the extents so picking also works with mirrored or zero scale.
        return OrientedBoundingBox(m_BoxSize * Float3::Abs(m_Transform.Scale) * 0.5f,
                                   Transform(m_Transform.Translation, m_Transform.Orientation));
    }

#if SE_EDITOR
    void PostFxVolume::OnDebugDraw(ActorDebugDraw& draw) const
    {
        if (m_IsUnbound || draw.Selected)
        {
            return;
        }
        Float3 corners[8];
        GetWorldBox().GetCorners(corners);
        draw.WireBox(corners, Float4(0.24f, 0.62f, 1.0f, 0.85f), 1.5f);
    }

    void PostFxVolume::OnDebugDrawSelected(ActorDebugDraw& draw) const
    {
        if (m_IsUnbound)
        {
            return;
        }

        // Face indices follow signed local axes (+X, -X, +Y, -Y, +Z, -Z), including reflections.
        const Float3 half = m_BoxSize * 0.5f;
        const Float3 axes[] = {
            m_Transform.LocalToWorldVector(Float3(half.X, 0, 0)),
            m_Transform.LocalToWorldVector(Float3(0, half.Y, 0)),
            m_Transform.LocalToWorldVector(Float3(0, 0, half.Z))
        };
        Float3 centers[6];
        for (int32 i = 0; i < 6; i++)
            centers[i] = GetPosition() + axes[i / 2] * (i % 2 ? -1.0f : 1.0f);

        const bool hasFace = draw.Face >= 0 && draw.Face < 6;
        if (hasFace)
        {
            const int32 axis = draw.Face / 2;
            draw.Quad(centers[draw.Face], axes[(axis + 1) % 3], axes[(axis + 2) % 3], Float4(0.2f, 0.65f, 1.0f, 0.3f));
        }
        Float3 corners[8];
        GetWorldBox().GetCorners(corners);
        draw.WireBox(corners, Float4(0.24f, 0.72f, 1.0f, 1.0f), 3.0f);
        for (int32 i = 0; i < 6; i++)
        {
            if (i != draw.Face)
            {
                draw.Point(centers[i], Float4(0.65f, 0.9f, 1.0f, 1.0f));
            }
        }
        // Opposite controls can overlap in an axial view or on a collapsed box.
        if (hasFace)
        {
            draw.Point(centers[draw.Face], Float4(1.0f, 0.75f, 0.15f, 1.0f));
        }
    }
#endif

    void PostFxVolume::UpdateBounds()
    {
        if (m_IsUnbound)
        {
            // A global volume has a location for framing, but no finite box to pick.
            m_Box = BoundingBox(m_Transform.Translation);
        }
        else
        {
            GetWorldBox().GetBoundingBox(m_Box);
        }
        BoundingSphere::FromBox(m_Box, m_Sphere);
    }

    void PostFxVolume::OnTransformChanged()
    {
        Actor::OnTransformChanged();
        UpdateBounds();
    }

    bool PostFxVolume::IntersectsItself(const Ray& ray, float& distance, Float3& normal)
    {
        return !m_IsUnbound && GetWorldBox().Intersects(ray, distance, normal);
    }

    void PostFxVolume::OnEnable()
    {
        GetScene()->Rendering.AddPostFxVolume(this);
        Actor::OnEnable();
    }

    void PostFxVolume::OnDisable()
    {
        GetScene()->Rendering.RemovePostFxVolume(this);
        Actor::OnDisable();
    }

    void PostFxVolume::Collect(RenderContext& renderContext) const
    {
        if (!(BlendWeight > Math::ZeroTolerance) || !IsActiveInHierarchy() || !renderContext.view.RenderLayersMask.HasLayer(GetLayer()))
            return;

        float weight = Math::Saturate(BlendWeight);
        if (!m_IsUnbound)
        {
            const auto box = GetWorldBox();
            // The box has unit transform scale: each component measures world distance to a face.
            const Float3 offset = box.Transformation.WorldToLocal(renderContext.view.WorldPosition);
            const float inside = (box.Extents - Float3::Abs(offset)).MinValue();
            if (!(inside > 0.0f))
            {
                return;
            }
            if (BlendRadius > 0.0f)
            {
                weight *= Math::Saturate(inside / BlendRadius);
            }
        }
        if (weight > Math::ZeroTolerance)
        {
            renderContext.list->AddSettingsBlend(this, weight, (m_BoxSize * m_Transform.Scale).LengthSquared());
        }
    }

    void PostFxVolume::Blend(PostProcessSettings& result, float weight) const
    {
        // Each mask belongs to the authored volume. Fields without an override keep the accumulated value.
#define BLEND_FIELD(group, field, lerp) \
        if (EnumHasAnyFlags(group##Override, group##Overrides::field)) \
            result.group.field = lerp(result.group.field, Settings.group.field, weight)
#define SELECT_FIELD(group, field) \
        if (weight >= 0.5f && EnumHasAnyFlags(group##Override, group##Overrides::field)) \
            result.group.field = Settings.group.field

        BLEND_FIELD(ToneMapping, WhiteTemperature, Math::Lerp);
        BLEND_FIELD(ToneMapping, WhiteTint, Math::Lerp);
        SELECT_FIELD(ToneMapping, Mode);

        BLEND_FIELD(ColorGrading, ColorSaturation, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorContrast, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorGamma, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorGain, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorOffset, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorSaturationShadows, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorContrastShadows, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorGammaShadows, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorGainShadows, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorOffsetShadows, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorSaturationMidtones, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorContrastMidtones, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorGammaMidtones, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorGainMidtones, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorOffsetMidtones, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorSaturationHighlights, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorContrastHighlights, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorGammaHighlights, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorGainHighlights, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ColorOffsetHighlights, Float4::Lerp);
        BLEND_FIELD(ColorGrading, ShadowsMax, Math::Lerp);
        BLEND_FIELD(ColorGrading, HighlightsMin, Math::Lerp);
        SELECT_FIELD(ColorGrading, LutTexture);
        BLEND_FIELD(ColorGrading, LutWeight, Math::Lerp);

        BLEND_FIELD(AutoExposure, ExposureCompensation, Math::Lerp);
        BLEND_FIELD(AutoExposure, MinEV100, Math::Lerp);
        BLEND_FIELD(AutoExposure, MaxEV100, Math::Lerp);
        BLEND_FIELD(AutoExposure, LowPercentile, Math::Lerp);
        BLEND_FIELD(AutoExposure, HighPercentile, Math::Lerp);
        BLEND_FIELD(AutoExposure, SpeedUp, Math::Lerp);
        BLEND_FIELD(AutoExposure, SpeedDown, Math::Lerp);

        BLEND_FIELD(Bloom, Intensity, Math::Lerp);
        BLEND_FIELD(Bloom, Threshold, Math::Lerp);
        BLEND_FIELD(Bloom, SoftKnee, Math::Lerp);
        BLEND_FIELD(Bloom, Scatter, Math::Lerp);
        BLEND_FIELD(Bloom, Tint, Float3::Lerp);

        BLEND_FIELD(Vignette, Intensity, Math::Lerp);
        BLEND_FIELD(Vignette, Tint, Float3::Lerp);
        BLEND_FIELD(Vignette, Smoothness, Math::Lerp);
        BLEND_FIELD(Vignette, Roundness, Math::Lerp);

        BLEND_FIELD(ChromaticAberration, Intensity, Math::Lerp);
        BLEND_FIELD(ChromaticAberration, StartRadius, Math::Lerp);

        BLEND_FIELD(LensFlare, Intensity, Math::Lerp);
        BLEND_FIELD(LensFlare, Threshold, Math::Lerp);
        BLEND_FIELD(LensFlare, Tint, Float3::Lerp);
        BLEND_FIELD(LensFlare, BokehSize, Math::Lerp);
        SELECT_FIELD(LensFlare, BokehShape);
        BLEND_FIELD(LensFlare, Tints, LensFlareTints::Lerp);
        BLEND_FIELD(LensFlare, DirtIntensity, Math::Lerp);
        SELECT_FIELD(LensFlare, DirtTexture);

        SELECT_FIELD(LocalExposure, Enabled);
        BLEND_FIELD(LocalExposure, HighlightContrast, Math::Lerp);
        BLEND_FIELD(LocalExposure, ShadowContrast, Math::Lerp);
        BLEND_FIELD(LocalExposure, DetailStrength, Math::Lerp);
        BLEND_FIELD(LocalExposure, SpatialRange, Math::Lerp);
        BLEND_FIELD(LocalExposure, MaxCorrectionEV, Math::Lerp);

#undef SELECT_FIELD
#undef BLEND_FIELD
    }

    void PostFxVolume::Serialize(SerializeContext& context)
    {
        Actor::Serialize(context);
        SERIALIZE_GET_OTHER_OBJ(PostFxVolume, context.otherObj);
        SERIALIZE_MEMBER(IsUnbound, m_IsUnbound);
        SERIALIZE_MEMBER(BoxSize, m_BoxSize);
        SERIALIZE(BlendRadius);
        SERIALIZE(BlendWeight);
        SERIALIZE(Priority);
        SERIALIZE(Settings);
        SERIALIZE(ToneMappingOverride);
        SERIALIZE(ColorGradingOverride);
        SERIALIZE(AutoExposureOverride);
        SERIALIZE(BloomOverride);
        SERIALIZE(VignetteOverride);
        SERIALIZE(ChromaticAberrationOverride);
        SERIALIZE(LensFlareOverride);
        SERIALIZE(LocalExposureOverride);
    }

    void PostFxVolume::Deserialize(DeserializeContext& context)
    {
        Actor::Deserialize(context);
        DESERIALIZE_MEMBER(IsUnbound, m_IsUnbound);
        DESERIALIZE_MEMBER(BoxSize, m_BoxSize);
        DESERIALIZE(BlendRadius);
        DESERIALIZE(BlendWeight);
        DESERIALIZE(Priority);
        DESERIALIZE(Settings);
        DESERIALIZE(ToneMappingOverride);
        DESERIALIZE(ColorGradingOverride);
        DESERIALIZE(AutoExposureOverride);
        DESERIALIZE(BloomOverride);
        DESERIALIZE(VignetteOverride);
        DESERIALIZE(ChromaticAberrationOverride);
        DESERIALIZE(LensFlareOverride);
        DESERIALIZE(LocalExposureOverride);
        m_BoxSize = Float3::Max(m_BoxSize, Float3::Zero);
        UpdateBounds();
    }
} // namespace SE
