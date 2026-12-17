#pragma once

#include <Runtime/Level/Actor.h>
#include <Runtime/Render/Assets/Texture/CubeTexture.h>
#include <Runtime/Resource/AssetRef.h>

namespace SE
{
    SE_ENUM(Reflect, API())
    enum class SkyLightSource
    {
        SpecifiedCubemap,
        RealtimeSky
    };

    SE_CLASS(Reflect, API(Attributes = "CreateMenus(\"Light/Sky Light\")"))
    class SE_API_RUNTIME SkyLight : public RenderActor
    {
        SCRIPTING_TYPE(SkyLight);
        SE_DEFINE_CLASS(SkyLight, RenderActor);
    public:
        SE_FIELD(API())
        SkyLightSource Source = SkyLightSource::SpecifiedCubemap;

        SE_FIELD(API())
        AssetRef<CubeTexture> Environment;

        SE_FIELD(API())
        Color LowerHemisphereColor = Colors::Black;

        SE_FIELD(API())
        bool LowerHemisphereIsSolidColor = true;

        SE_FIELD(API())
        Color Color = Colors::White;

        SE_FIELD(API(Attributes = "Limit(0)"))
        float Intensity = 1.0f;

        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;
        void RenderDraw(RenderContext& context) override;
        void RenderDraw(RenderContextBatch& batch) override;

    protected:
        void OnEnable() override;
        void OnDisable() override;
        void OnLayerChanged() override;
        void OnActiveInTreeChanged() override;

    private:
        void OnEnvironmentLoaded();
        uint64 m_EnvironmentRevision = 0;
        static int64 s_EnableOrder;
        uint64 m_EnableOrder = 0;
        int32 m_SceneRenderingKey = -1;
    };
}
