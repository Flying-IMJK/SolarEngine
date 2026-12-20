#pragma once

#include <Runtime/Level/Actor.h>
#include <Runtime/Render/Assets/Geometry/Model.h>
#include <Runtime/Resource/Assets/Materials/MaterialInstance.h>
#include <Runtime/Utilities/Variant.h>

namespace SE
{
    /// Scene registration and per-actor overrides shared by finite water and the ocean.
    SE_CLASS(Reflect, API(Abstract))
    class SE_API_RUNTIME WaterBody : public RenderActor
    {
        SCRIPTING_TYPE_NO_SPAWN(WaterBody);
        static WaterBody* Spawn(const SpawnParams& params) { return nullptr; }
        explicit WaterBody(const SpawnParams& params);
        SE_DEFINE_CLASS(WaterBody, RenderActor);

    public:
        SE_FIELD(API(Attributes="EditorOrder(20), EditorDisplay(\"Water\")"))
        AssetRef<MaterialBase> Material;

        /// Borrowed on the scene thread. Returns null until the assigned water material is ready.
        SE_FUNCTION(API())
        MaterialInstance* GetMaterialInstance() const;

        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;
        using RenderActor::RenderDraw;
        void RenderDraw(RenderContextBatch& renderContextBatch) override;

    protected:
        void OnEnable() override;
        void OnDisable() override;
        void OnLayerChanged() override;

        void RegisterWaterDraw(RenderContext& renderContext, MaterialInstance* instance, bool ocean);

        int32 m_SceneRenderingKey = -1;

    private:
        struct ParameterOverride
        {
            UID                   ParameterID;
            MaterialParameterType Type = MaterialParameterType::Invalid;
            String                TypeName;
            Variant               Value;
        };

        bool                       m_InitializeOcean = false;
        AssetRef<MaterialInstance> m_MaterialInstance;
        List<ParameterOverride>    m_PendingOverrides;

        void OnMaterialChanged();
        void OnMaterialLoaded();
    };

    /// A finite lake or river using a model asset.
    SE_CLASS(Reflect, API(Attributes = "CreateMenus(\"Water/Water Surface\")"))
    class SE_API_RUNTIME Water : public WaterBody
    {
        SCRIPTING_TYPE(Water);
        SE_DEFINE_CLASS(Water, WaterBody);

    public:
        SE_FIELD(API(Attributes="EditorOrder(10), EditorDisplay(\"Water\")"))
        AssetRef<Model> Model;

        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;
        void RenderDraw(RenderContext& renderContext) override;

    protected:
        void OnEnable() override;
        void OnTransformChanged() override;

    private:
        void UpdateBounds();
    };
} // namespace SE
