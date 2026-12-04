#include <Runtime/Level/Actors/SkyLight.h>

#include <Runtime/Core/Platform/Platform.h>
#include <Runtime/Core/Serialization/Serialization.h>
#include <Runtime/Level/Scene/Scene.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Resource/AssetRefSerialize.h>

namespace SE
{
    int64 SkyLight::s_EnableOrder = 0;

    SkyLight::SkyLight(const SpawnParams& params) : RenderActor(params)
    {
        m_EnableOrder = Platform::AtomicIncrement(&s_EnableOrder);
        m_DrawCategory = SceneRendering::PreRender;
        m_DrawNoCulling = 1;
        Environment.Loaded.Bind<SkyLight, &SkyLight::OnEnvironmentLoaded>(this);
    }

    void SkyLight::OnEnvironmentLoaded()
    {
        ++m_EnvironmentRevision;
    }

    void SkyLight::OnEnable()
    {
        m_EnableOrder = Platform::AtomicIncrement(&s_EnableOrder);
        GetScene()->Rendering.AddRender(this, m_SceneRenderingKey);
        Actor::OnEnable();
    }

    void SkyLight::OnDisable()
    {
        GetScene()->Rendering.RemoveRender(this, m_SceneRenderingKey);
        Actor::OnDisable();
    }

    void SkyLight::OnLayerChanged()
    {
        Actor::OnLayerChanged();
        if (m_SceneRenderingKey != -1)
            GetScene()->Rendering.UpdateRender(this, m_SceneRenderingKey);
    }

    void SkyLight::OnActiveInTreeChanged()
    {
        // Standalone preview actors are collected by their task without entering play.
        if (!GetScene() && IsActiveInHierarchy())
            m_EnableOrder = Platform::AtomicIncrement(&s_EnableOrder);
        Actor::OnActiveInTreeChanged();
    }

    void SkyLight::RenderDraw(RenderContext& context)
    {
        RendererSkyLightData light;
        light.ID = GetID();
        light.EnableOrder = m_EnableOrder;
        light.Position = GetPosition();
        light.Color = Color.ToFloat3() * Math::Max(0.0f, Intensity);
        light.Realtime = Source == SkyLightSource::RealtimeSky;
        light.LowerHemisphereIsSolidColor = LowerHemisphereIsSolidColor;
        light.LowerHemisphereColor = LowerHemisphereColor.ToFloat3();
        light.Image = Environment.Get();
        light.ImageRevision = m_EnvironmentRevision;
        context.list->SkyLights.Add(light);
    }

    void SkyLight::RenderDraw(RenderContextBatch& batch)
    {
        RenderDraw(batch.GetMainContext());
    }

    void SkyLight::Serialize(SerializeContext& context)
    {
        Actor::Serialize(context);
        SERIALIZE_GET_OTHER_OBJ(SkyLight, context.otherObj);
        SERIALIZE(Source);
        SERIALIZE(Environment);
        SERIALIZE(Color);
        SERIALIZE(Intensity);
        SERIALIZE(LowerHemisphereIsSolidColor);
        SERIALIZE(LowerHemisphereColor);
    }

    void SkyLight::Deserialize(DeserializeContext& context)
    {
        Actor::Deserialize(context);
        DESERIALIZE(Source);
        DESERIALIZE(Environment);
        DESERIALIZE(Color);
        DESERIALIZE(Intensity);
        DESERIALIZE(LowerHemisphereIsSolidColor);
        DESERIALIZE(LowerHemisphereColor);
    }
}
