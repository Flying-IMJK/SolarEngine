#include <Runtime/Level/Actors/Water.h>

#include <Runtime/Core/Serialization/Serialization.h>
#include <Runtime/Level/Actors/Ocean.h>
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
    WaterBody::WaterBody(const SpawnParams& params) : RenderActor(params)
    {
        // The surface can be behind the camera while the eye is submerged.
        m_DrawNoCulling = true;
        m_DrawCategory  = SceneRendering::SceneDraw;
        Material.Changed.Bind<WaterBody, &WaterBody::OnMaterialChanged>(this);
        Material.Loaded.Bind<WaterBody, &WaterBody::OnMaterialLoaded>(this);
    }

    MaterialInstance* WaterBody::GetMaterialInstance() const
    {
        if (!m_MaterialInstance || !m_MaterialInstance->IsReady() || m_MaterialInstance->GetInfo().Domain != MaterialDomain::Water)
        {
            return nullptr;
        }
        return m_MaterialInstance.Get();
    }

    void WaterBody::OnMaterialChanged()
    {
        m_InitializeOcean  = TypeTryCast<Ocean>(this) != nullptr;
        m_MaterialInstance = nullptr;
        m_PendingOverrides.Clear();
    }

    void WaterBody::OnMaterialLoaded()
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

        // Only seed a newly assigned material. An explicit empty override list must stay empty on reload.
        if (m_InitializeOcean)
        {
            for (const Char* name : {SE_TEXT("Swells Amplitude"), SE_TEXT("Waves Amplitude"), SE_TEXT("Ripples Amplitude")})
            {
                auto parameter = m_MaterialInstance->Params.Get(StringView(name));
                if (parameter && parameter->TrySetValue(Variant(1.0f)) == MaterialParameterSetResult::Success)
                    parameter->SetIsOverride(true);
            }
            m_InitializeOcean = false;
        }

        for (const ParameterOverride& item : m_PendingOverrides)
        {
            MaterialParameter* parameter = m_MaterialInstance->Params.Get(item.ParameterID);
            if (parameter && parameter->GetParameterType() == item.Type && parameter->GetTypeName() == item.TypeName &&
                parameter->TrySetValue(item.Value) == MaterialParameterSetResult::Success)
            {
                parameter->SetIsOverride(true);
            }
            else
            {
                LOG_WARNING("Water", "Cannot apply water parameter override {0} on {1}.", item.ParameterID, GetName());
            }
        }
        m_PendingOverrides.Clear();
    }

    void WaterBody::Serialize(SerializeContext& context)
    {
        Actor::Serialize(context);
        SERIALIZE_GET_OTHER_OBJ(WaterBody, context.otherObj);
        SERIALIZE(Material);
        if (m_InitializeOcean)
            return;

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

    void WaterBody::Deserialize(DeserializeContext& context)
    {
        Actor::Deserialize(context);
        DESERIALIZE(Material);
        const auto overrides = SERIALIZE_FIND_MEMBER(context.stream, "Overrides");
        if (overrides == context.stream->MemberEnd() || !overrides->value.IsArray() || !Material)
        {
            return;
        }

        m_InitializeOcean = false;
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

    void WaterBody::RegisterWaterDraw(RenderContext& renderContext, MaterialInstance* instance, bool ocean)
    {
        // Resolve the first override by ID, in the same order as MaterialParams::Bind.
        WaterDrawData water = {GetScene() ? GetScene()->Rendering.GetWaterSimulation() : nullptr, 0, ocean};
        const Char* names[] = {SE_TEXT("Swells Amplitude"), SE_TEXT("Waves Amplitude"), SE_TEXT("Ripples Amplitude")};
        for (uint32 i = 0; i < 3; ++i)
        {
            MaterialBase* material = instance;
            auto parameter = material->Params.Get(StringView(names[i]));
            while (parameter && material->IsMaterialInstance() && !parameter->GetIsOverride())
            {
                material  = static_cast<MaterialInstance*>(material)->GetBaseMaterial();
                parameter = material ? material->Params.Get(parameter->GetParameterID()) : nullptr;
            }
            if (parameter && parameter->GetParameterType() == MaterialParameterType::Float && parameter->GetValue().AsFloat > 0)
                water.Bands |= 1u << i;
        }
        renderContext.list->WaterDraws[static_cast<IMaterial*>(instance)] = water;
    }

    Water::Water(const SpawnParams& params) : WaterBody(params)
    {
        Model.Changed.Bind<Water, &Water::UpdateBounds>(this);
        Model.Loaded.Bind<Water, &Water::UpdateBounds>(this);
        Model = AssetContent::LoadAsyncInternal<::SE::Model>(SE_TEXT("Assets/Models/plane"));
    }

    void Water::Serialize(SerializeContext& context)
    {
        WaterBody::Serialize(context);
        SERIALIZE_GET_OTHER_OBJ(Water, context.otherObj);
        SERIALIZE(Model);
    }

    void Water::Deserialize(DeserializeContext& context)
    {
        WaterBody::Deserialize(context);
        DESERIALIZE(Model);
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
        WaterBody::OnEnable();
    }

    void WaterBody::OnEnable()
    {
        GetScene()->Rendering.AddRender(this, m_SceneRenderingKey);
        Actor::OnEnable();
    }

    void WaterBody::OnDisable()
    {
        GetScene()->Rendering.RemoveRender(this, m_SceneRenderingKey);
        Actor::OnDisable();
    }

    void Water::OnTransformChanged()
    {
        Actor::OnTransformChanged();
        UpdateBounds();
    }

    void WaterBody::OnLayerChanged()
    {
        Actor::OnLayerChanged();
        if (m_SceneRenderingKey != -1)
        {
            GetScene()->Rendering.UpdateRender(this, m_SceneRenderingKey);
        }
    }

    void WaterBody::RenderDraw(RenderContextBatch& renderContextBatch)
    {
        RenderDraw(renderContextBatch.GetMainContext());
    }

    void Water::RenderDraw(RenderContext& renderContext)
    {
        MaterialInstance* instance = GetMaterialInstance();
        if (!instance || !Model || !Model->IsLoaded() || !Model->CanBeRendered())
        {
            return;
        }

        const auto&  view   = renderContext.view;
        const Float3 center = m_Sphere.Center - view.Origin;
        int32 lod = RenderUtils::ComputeModelLOD(Model.Get(), center, m_Sphere.Radius, renderContext);
        if (lod < 0)
        {
            return;
        }
        lod = Model->ClampLODIndex(lod + view.ModelLODBias);
        RegisterWaterDraw(renderContext, instance, false);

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
            renderContext.list->AddDrawCall(renderContext, DrawPass::WaterSurface, GetStaticFlags(), draw, false);
        }
    }
} // namespace SE
