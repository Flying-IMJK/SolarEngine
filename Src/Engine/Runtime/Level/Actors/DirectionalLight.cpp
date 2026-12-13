
#include "DirectionalLight.h"

#include "Runtime/Core/Serialization/Serialization.h"
#include "Runtime/Render/RenderList.h"

namespace SE
{
    DirectionalLight::DirectionalLight(const SpawnParams& params)
        : LightWithShadow(params)
    {
        m_DrawNoCulling = 1;
    }

#if SE_EDITOR
    void DirectionalLight::OnDebugDrawSelected(ActorDebugDraw& draw) const
    {
        const Float4 color(1.0f, 0.84f, 0.25f, 1.0f);
        const Float3 tip = GetPosition() + GetForward() * 5.0f;
        const Float3 base = tip - GetForward() * 5.0f;
        const Float3 right = GetTransform().GetRight();
        const Float3 up = GetTransform().GetUp();
        draw.Line(GetPosition(), tip, color, 2.5f);
        draw.Line(tip, base + right, color, 2.5f);
        draw.Line(tip, base - right, color, 2.5f);
        draw.Line(tip, base + up, color, 2.5f);
        draw.Line(tip, base - up, color, 2.5f);
    }
#endif

    void DirectionalLight::RenderDraw(RenderContext& renderContext)
    {
        float brightness = Illuminance;
        AdjustBrightness(renderContext.view, brightness);
        const Float3 position = GetPosition() - renderContext.view.Origin;
        if (Illuminance > Math::ZeroTolerance
            /*&& EnumHasAnyFlags(renderContext.view.flags, ViewFlags::DirectionalLights)*/
            && EnumHasAnyFlags(renderContext.view.Pass, DrawPass::GBuffer)
            && (ViewDistance < Math::ZeroTolerance || Float3::DistanceSquared(renderContext.view.Position, position) < ViewDistance * ViewDistance))
        {
            RendererDirectionalLightData data  = {};
            data.Position = position;
            data.MinRoughness    = MinRoughness;
            data.ShadowsDistance = ShadowsDistance;
            data.Illuminance     = Color.ToFloat3() * (Color.A * brightness);
            data.ShadowsStrength = ShadowsStrength;
            data.Direction = GetForward();
            data.ShadowsFadeDistance = ShadowsFadeDistance;
            data.ShadowsNormalOffsetScale = ShadowsNormalOffsetScale;
            data.ShadowsDepthBias = ShadowsDepthBias;
            data.ShadowsSharpness = ShadowsSharpness;
            data.VolumetricScatteringIntensity = VolumetricScatteringIntensity;
            data.IndirectLightingIntensity = IndirectLightingIntensity;
            data.CastVolumetricShadow = CastVolumetricShadow;
            data.RenderedVolumetricFog = 0;
            data.ShadowsMode = ShadowsMode;
            data.CascadeCount = CascadeCount;
            data.Cascade1Spacing = Cascade1Spacing;
            data.Cascade2Spacing = Cascade2Spacing;
            data.Cascade3Spacing = Cascade3Spacing;
            data.Cascade4Spacing = Cascade4Spacing;

            data.PartitionMode = PartitionMode;
            // data.ContactShadowsLength = ContactShadowsLength;
            data.StaticFlags = GetStaticFlags();
            data.ID = GetID();
            renderContext.list->DirectionalLights.Add(data);
        }
    }

    void DirectionalLight::RenderDraw(RenderContextBatch& batch)
    {
        RenderDraw(batch.GetMainContext());
    }

    void DirectionalLight::Serialize(SerializeContext& context)
    {
        // Base
        Light::Serialize(context);

        SERIALIZE_GET_OTHER_OBJ(DirectionalLight, context.otherObj);

        SERIALIZE(Illuminance);
        SERIALIZE(CascadeCount);
        SERIALIZE(Cascade1Spacing);
        SERIALIZE(Cascade2Spacing);
        SERIALIZE(Cascade3Spacing);
        SERIALIZE(Cascade4Spacing);

        SERIALIZE(PartitionMode);
    }

    void DirectionalLight::Deserialize(DeserializeContext& context)
    {
        // Base
        Light::Deserialize(context);

        DESERIALIZE(Illuminance);
        DESERIALIZE(CascadeCount);
        DESERIALIZE(Cascade1Spacing);
        DESERIALIZE(Cascade2Spacing);
        DESERIALIZE(Cascade3Spacing);
        DESERIALIZE(Cascade4Spacing);

        DESERIALIZE(PartitionMode);
    }

    bool DirectionalLight::IntersectsItself(const Ray& ray, float& distance, Float3& normal)
    {
        return false;
    }

    void DirectionalLight::OnTransformChanged()
    {
        // Base
        Light::OnTransformChanged();

        m_Box = BoundingBox(m_Transform.Translation);
        m_Sphere = BoundingSphere(m_Transform.Translation, 0.0f);
    }
} // SE
