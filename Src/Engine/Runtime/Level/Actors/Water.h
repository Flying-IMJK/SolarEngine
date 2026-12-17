#pragma once

#include <Runtime/Level/Actor.h>
#include <Runtime/Render/Assets/Geometry/Model.h>
#include <Runtime/Resource/Assets/Materials/MaterialInstance.h>
#include <Runtime/Utilities/Variant.h>

namespace SE
{
    /// A lake or river mesh with its own overrides on a shared water material.
    SE_CLASS(Reflect, API(Attributes = "CreateMenus(\"Water/Water Surface\")"))
    class SE_API_RUNTIME Water : public RenderActor
    {
        SCRIPTING_TYPE(Water);
        SE_DEFINE_CLASS(Water, RenderActor);

    public:
        SE_FIELD(API(Attributes="EditorOrder(10), EditorDisplay(\"Water\")"))
        AssetRef<Model> Model;

        SE_FIELD(API(Attributes="EditorOrder(20), EditorDisplay(\"Water\")"))
        AssetRef<MaterialBase> Material;

        /// Borrowed on the scene thread. Returns null until the assigned water material is ready.
        SE_FUNCTION(API())
        MaterialInstance* GetMaterialInstance() const;

        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;
        void RenderDraw(RenderContext& renderContext) override;
        void RenderDraw(RenderContextBatch& renderContextBatch) override;

    protected:
        void OnEnable() override;
        void OnDisable() override;
        void OnTransformChanged() override;
        void OnLayerChanged() override;

    private:
        struct ParameterOverride
        {
            UID                   ParameterID;
            MaterialParameterType Type = MaterialParameterType::Invalid;
            String                TypeName;
            Variant               Value;
        };

        int32                      m_SceneRenderingKey = -1;
        AssetRef<MaterialInstance> m_MaterialInstance;
        List<ParameterOverride>    m_PendingOverrides;

        void UpdateBounds();
        void OnMaterialChanged();
        void OnMaterialLoaded();
    };
} // namespace SE
