#include <Runtime/Level/Actors/Water.h>

#include <Runtime/Core/Serialization/Serialization.h>
#include <Runtime/Level/Scene/Scene.h>
#include <Runtime/Render/Assets/Texture/TextureBase.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Render/RenderPass/WaterPass.h>
#include <Runtime/Render/Utils/RenderUtils.h>
#include <Runtime/Resource/AssetContent.h>
#include <Runtime/Resource/AssetRefSerialize.h>

namespace SE
{
    Water::Water(const SpawnParams& params) : RenderActor(params)
    {
        m_DrawCategory = SceneRendering::SceneDraw;
        Model.Changed.Bind<Water, &Water::UpdateBounds>(this);
        Model.Loaded.Bind<Water, &Water::UpdateBounds>(this);
        Material.Changed.Bind<Water, &Water::OnMaterialChanged>(this);
        Material.Loaded.Bind<Water, &Water::OnMaterialLoaded>(this);
        Model = AssetContent::LoadAsyncInternal<::SE::Model>(SE_TEXT("Assets/Models/plane"));
    }

    MaterialInstance* Water::GetMaterialInstance() const
    {
        if (!m_MaterialInstance || !m_MaterialInstance->IsReady() || m_MaterialInstance->GetInfo().Domain != MaterialDomain::Water)
        {
            return nullptr;
        }
        return m_MaterialInstance.Get();
    }

    void Water::OnMaterialChanged()
    {
        m_MaterialInstance = nullptr;
        m_PendingOverrides.Clear();
    }

    void Water::OnMaterialLoaded()
    {
        if (!Material || !Material->IsLoaded() || !Material->IsReady() || Material->GetInfo().Domain != MaterialDomain::Water)
        {
            return;
        }

        // A live instance already follows parent parameter changes across reimports.
        if (!m_MaterialInstance)
        {
            m_MaterialInstance = Material->CreateVirtualInstance();
        }
        if (!m_MaterialInstance)
        {
            return;
        }

        for (const ParameterOverride& item : m_PendingOverrides)
        {
            MaterialParameter* parameter = m_MaterialInstance->Params.Get(item.ParameterID);
            if (parameter && parameter->GetParameterType() == item.Type && parameter->GetTypeName() == item.TypeName &&
                parameter->TrySetValue(item.Value) == MaterialParameterSetResult::Success)
            {
                parameter->SetIsOverride(true);
            }
        }
        m_PendingOverrides.Clear();
    }

    void Water::Serialize(SerializeContext& context)
    {
        Actor::Serialize(context);
        SERIALIZE_GET_OTHER_OBJ(Water, context.otherObj);
        SERIALIZE(Model);
        SERIALIZE(Material);

        auto& stream = context.stream;
        stream.JKEY("Overrides");
        stream.StartArray();
        auto writeOverride = [&](const UID& id, MaterialParameterType type, const String& typeName, const Variant& value)
        {
            stream.StartObject();
            stream.JKEY("ParameterID");
            stream.UUID(id);
            stream.JKEY("Type");
            stream.Int(static_cast<int32>(type));
            stream.JKEY("TypeName");
            stream.String(typeName);
            stream.JKEY("Value");
            switch (type)
            {
                case MaterialParameterType::Bool:
                    Serialization::Serialize(context, value.AsBool);
                    break;
                case MaterialParameterType::Integer:
                    Serialization::Serialize(context, value.AsInt);
                    break;
                case MaterialParameterType::Float:
                    Serialization::Serialize(context, value.AsFloat);
                    break;
                case MaterialParameterType::Vector2:
                    Serialization::Serialize(context, value.AsFloat2());
                    break;
                case MaterialParameterType::Vector3:
                    Serialization::Serialize(context, value.AsFloat3());
                    break;
                case MaterialParameterType::Vector4:
                    Serialization::Serialize(context, value.AsFloat4());
                    break;
                case MaterialParameterType::Color:
                    Serialization::Serialize(context, value.AsColor());
                    break;
                case MaterialParameterType::Matrix:
                    Serialization::Serialize(context, value.AsMatrix());
                    break;
                case MaterialParameterType::Texture:
                case MaterialParameterType::CubeTexture:
                case MaterialParameterType::NormalMap:
                    stream.UUID(static_cast<UID>(value));
                    break;
                default:
                    ENGINE_UNREACHABLE_CODE();
                    break;
            }
            stream.EndObject();
        };

        if (m_MaterialInstance)
        {
            for (const MaterialParameter& parameter : m_MaterialInstance->Params)
            {
                if (parameter.GetIsOverride())
                {
                    writeOverride(parameter.GetParameterID(), parameter.GetParameterType(), parameter.GetTypeName(), parameter.GetValue());
                }
            }
        }
        else
        {
            // A scene can be saved again before its asynchronous material load completes.
            for (const ParameterOverride& item : m_PendingOverrides)
            {
                writeOverride(item.ParameterID, item.Type, item.TypeName, item.Value);
            }
        }
        stream.EndArray();
    }

    void Water::Deserialize(DeserializeContext& context)
    {
        Actor::Deserialize(context);
        DESERIALIZE(Model);
        DESERIALIZE(Material);
        const auto overrides = SERIALIZE_FIND_MEMBER(context.stream, "Overrides");
        if (overrides == context.stream->MemberEnd() || !overrides->value.IsArray() || !Material)
        {
            return;
        }

        m_PendingOverrides.Clear();
        if (m_MaterialInstance)
        {
            for (MaterialParameter& parameter : m_MaterialInstance->Params)
            {
                parameter.SetIsOverride(false);
            }
        }
        for (const auto& entry : overrides->value.GetArray())
        {
            DeserializeContext::StreamScope scope(context, entry);
            ParameterOverride item;
            DESERIALIZE_MEMBER(ParameterID, item.ParameterID);
            DESERIALIZE_MEMBER(Type, item.Type);
            DESERIALIZE_MEMBER(TypeName, item.TypeName);
            const auto value = SERIALIZE_FIND_MEMBER(context.stream, "Value");
            if (value == context.stream->MemberEnd())
            {
                continue;
            }
            DeserializeContext::StreamScope valueScope(context, value->value);
            auto readValue = [&](auto data)
            {
                Serialization::Deserialize(context, data);
                item.Value = Variant(data);
            };
            switch (item.Type)
            {
                case MaterialParameterType::Bool:
                    readValue(bool{});
                    break;
                case MaterialParameterType::Integer:
                    readValue(int32{});
                    break;
                case MaterialParameterType::Float:
                    readValue(float{});
                    break;
                case MaterialParameterType::Vector2:
                    readValue(Float2{});
                    break;
                case MaterialParameterType::Vector3:
                    readValue(Float3{});
                    break;
                case MaterialParameterType::Vector4:
                    readValue(Float4{});
                    break;
                case MaterialParameterType::Color:
                    readValue(Color{});
                    break;
                case MaterialParameterType::Matrix:
                    readValue(Matrix{});
                    break;
                case MaterialParameterType::Texture:
                case MaterialParameterType::CubeTexture:
                case MaterialParameterType::NormalMap:
                {
                    UID id;
                    Serialization::Deserialize(context, id);
                    item.Value = Variant(AssetContent::LoadAsync<TextureBase>(id));
                    break;
                }
                default:
                    continue;
            }
            m_PendingOverrides.Add(MoveTemp(item));
        }
        OnMaterialLoaded();
    }

    void Water::UpdateBounds()
    {
        if (Model && Model->IsLoaded() && Model->LODs.HasItems())
        {
            m_Box = Model->GetBox(m_Transform);
            // The material can change wave height without changing the model or transform.
            m_Box.Minimum -= WaterPass::MaxWaveAmplitude;
            m_Box.Maximum += WaterPass::MaxWaveAmplitude;
        }
        else
        {
            m_Box = BoundingBox(m_Transform.Translation);
        }
        BoundingSphere::FromBox(m_Box, m_Sphere);
        if (m_SceneRenderingKey != -1)
        {
            GetScene()->Rendering.UpdateRender(this, m_SceneRenderingKey);
        }
    }

    void Water::OnEnable()
    {
        UpdateBounds();
        GetScene()->Rendering.AddRender(this, m_SceneRenderingKey);
        Actor::OnEnable();
    }

    void Water::OnDisable()
    {
        GetScene()->Rendering.RemoveRender(this, m_SceneRenderingKey);
        Actor::OnDisable();
    }

    void Water::OnTransformChanged()
    {
        Actor::OnTransformChanged();
        UpdateBounds();
    }

    void Water::OnLayerChanged()
    {
        Actor::OnLayerChanged();
        if (m_SceneRenderingKey != -1)
        {
            GetScene()->Rendering.UpdateRender(this, m_SceneRenderingKey);
        }
    }

    void Water::RenderDraw(RenderContextBatch& renderContextBatch)
    {
        // A batch can pass culling solely because of a shadow frustum.
        RenderContext& main = renderContextBatch.GetMainContext();
        BoundingSphere bounds = m_Sphere;
        bounds.Center -= main.view.Origin;
        if (main.view.cullingFrustum.Intersects(bounds))
        {
            RenderDraw(main);
        }
    }

    void Water::RenderDraw(RenderContext& renderContext)
    {
        MaterialInstance* instance = GetMaterialInstance();
        if (!instance || !Model || !Model->IsLoaded() || !Model->CanBeRendered())
        {
            return;
        }

        const auto& view = renderContext.view;
        const Float3 center = m_Sphere.Center - view.Origin;
        int32 lod = RenderUtils::ComputeModelLOD(Model.Get(), center, m_Sphere.Radius, renderContext);
        if (lod < 0)
        {
            return;
        }
        lod = Model->ClampLODIndex(lod + view.ModelLODBias);
        Matrix world;
        GetLocalToWorldMatrix(world);
        view.GetWorldMatrix(world);
        for (const Mesh& mesh : Model->LODs[lod].Meshes)
        {
            if (!mesh.IsInitialized() || mesh.GetTriangleCount() == 0)
            {
                continue;
            }
            DrawCall draw;
            mesh.GetDrawCallGeometry(draw);
            draw.InstanceCount        = 1;
            draw.Material             = instance;
            draw.World                = world;
            draw.ObjectPosition       = center;
            draw.ObjectRadius         = m_Sphere.Radius;
            draw.WorldDeterminantSign = 1.0f;
            if (world.RotDeterminant() < 0.0f)
            {
                draw.WorldDeterminantSign = -1.0f;
            }
            draw.Surface.GeometrySize    = mesh.GetBox().GetSize();
            draw.Surface.PrevWorld       = world;
            draw.Surface.LightmapUVsArea = Rectangle::Empty;
            draw.Surface.LODDitherFactor = 0.0f;
            renderContext.list->AddDrawCall(renderContext, DrawPass::Water, GetStaticFlags(), draw, false);
        }
    }
} // namespace SE
