
#include <Runtime/Level/Actor.h>

#include <Runtime/Core/Profiler/ProfilerCPU.h>
#include <Runtime/Core/Scripting/ManagedCLR/CLRClass.h>
#include <Runtime/Core/Scripting/Scripting.h>
#include <Runtime/Core/Serialization/JsonTools.h>
#include <Runtime/Core/Serialization/JsonWriters.hpp>
#include <Runtime/Core/Serialization/MemoryReadStream.h>
#include <Runtime/Core/Serialization/MemoryWriteStream.h>
#include <Runtime/Core/Serialization/Serialization.h>
#include <Runtime/Core/Thread/Threading.h>
#include <Runtime/Core/Types/Collections/HashSet.h>
#include <Runtime/Level/Level.h>
#include <Runtime/Level/Prefabs/Prefab.h>
#include <Runtime/Level/Prefabs/PrefabManager.h>
#include <Runtime/Level/SceneObjectsFactory.h>
#include <Runtime/Level/SceneQuery.h>
#include <Runtime/Resource/AssetContent.h>

namespace SE
{
#define ACTOR_ORIENTATION_EPSILON 0.000000001f

    Actor::Actor(const SpawnParams& params)
        : SceneObject(params)
        , m_IsActive(true)
        , m_IsActiveInHierarchy(true)
        , m_IsPrefabRoot(false)
        , m_IsEnabled(false)
        , m_Layer(0)
        , m_StaticFlags(StaticMask::FullyStatic)
        , m_LocalTransform(Transform::Identity)
        , m_Transform(Transform::Identity)
        , m_Sphere(BoundingSphere::Empty)
        , m_Box(BoundingBox::Zero)
        , m_Scene(nullptr)
    {
        m_DrawNoCulling = 0;
        m_DrawCategory = 0;
    }

    RenderActor::RenderActor(const SpawnParams& params)
        : Actor(params)
    {
    }

    Actor::~Actor() = default;

    static constexpr int32 ActorClipboardEngineBuild = 1;
    // Engine build, object count and JSON size, excluding the variable-length ID list.
    static constexpr int32 ActorClipboardFixedSize = 3 * sizeof(int32);

    List<byte> Actor::ToBytes(const List<Actor*>& actors)
    {
        List<byte> result;
        if (actors.IsEmpty())
        {
            return result;
        }
        List<UID>    ids(actors.Count());
        HashSet<UID> usedIds;
        for (Actor* actor : actors)
        {
            if (!actor || TypeIs<Scene>(actor) || !actor->GetID().IsValid() || !usedIds.Add(actor->GetID()) || (actor->HasPrefabLink() && !actor->GetPrefabObjectID().IsValid()))
            {
                LOG_ERROR("Level", "Cannot serialize actor clipboard data: invalid, duplicate, or unsupported actor.");
                return result;
            }
            ids.Add(actor->GetID());
        }

        Json::StringBuffer buffer;
        CompactJsonWriter  writer(buffer);
        writer.StartArray();
        SerializeContext context(writer);
        for (Actor* actor : actors)
        {
            if (!Serialization::Serialize(context, static_cast<SceneObject*>(actor)))
            {
                return result;
            }
        }
        writer.EndArray();

        const size_t size = ActorClipboardFixedSize + ids.Count() * sizeof(UID) + buffer.GetSize();
        if (size > Max_int32)
        {
            LOG_ERROR("Level", "Actor clipboard data is too large.");
            return result;
        }

        MemoryWriteStream stream(static_cast<uint32>(size));
        stream.WriteInt32(ActorClipboardEngineBuild);
        stream.Write(ids);
        stream.WriteInt32(static_cast<int32>(buffer.GetSize()));
        stream.WriteBytes(buffer.GetString(), static_cast<uint32>(buffer.GetSize()));
        result.Set(stream.GetHandle(), static_cast<int32>(stream.GetPosition()));
        return result;
    }

    List<UID> Actor::TryGetSerializedObjectsIds(const Span<byte>& data)
    {
        List<UID> ids;
        if (data.IsInvalid() || data.Length() <= ActorClipboardFixedSize)
        {
            return ids;
        }

        MemoryReadStream stream(data.Get(), data.Length());
        int32            engineBuild;
        int32            count;
        stream.ReadInt32(&engineBuild);
        stream.ReadInt32(&count);
        if (engineBuild != ActorClipboardEngineBuild || count <= 0 || count > (data.Length() - ActorClipboardFixedSize) / static_cast<int32>(sizeof(UID)))
        {
            return ids;
        }

        ids.Resize(count, false);
        stream.ReadBytes(ids.Get(), static_cast<uint32>(count * sizeof(UID)));
        int32 jsonSize;
        stream.ReadInt32(&jsonSize);
        if (jsonSize <= 0 || static_cast<uint32>(jsonSize) > stream.GetLength() - stream.GetPosition())
        {
            ids.Clear();
            return ids;
        }

        HashSet<UID> usedIds;
        for (const UID& id : ids)
        {
            if (!id.IsValid() || !usedIds.Add(id))
            {
                ids.Clear();
                break;
            }
        }
        return ids;
    }

    List<Actor*> Actor::FromBytes(const Span<byte>& data, const List<UID>& newIds, Actor* pasteParent)
    {
        List<Actor*> actors;
        if (!Level::IsAnySceneLoaded() || (pasteParent && !pasteParent->GetScene()) || data.IsInvalid() || data.Length() <= ActorClipboardFixedSize)
        {
            LOG_ERROR("Level", "Cannot deserialize actor clipboard data.");
            return actors;
        }

        MemoryReadStream stream(data.Get(), data.Length());
        int32            engineBuild;
        int32            count;
        stream.ReadInt32(&engineBuild);
        stream.ReadInt32(&count);
        if (engineBuild != ActorClipboardEngineBuild || count <= 0 || count != newIds.Count() ||
            count > (data.Length() - ActorClipboardFixedSize) / static_cast<int32>(sizeof(UID)))
        {
            LOG_ERROR("Level", "Actor clipboard data requires a valid header and one new ID per serialized actor.");
            return actors;
        }

        // Read the original IDs directly into the mapping in clipboard order.
        auto modifier         = SerializeModifierCache::Modifier.Get();
        modifier->EngineBuild = engineBuild;
        HashSet<UID> usedIds;
        for (const UID& newId : newIds)
        {
            UID id;
            stream.Read(id);
            if (!id.IsValid() || modifier->IdsMapping.ContainsKey(id) || !newId.IsValid() || !usedIds.Add(newId) || Scripting::TryFindObject(newId))
            {
                LOG_ERROR("Level", "Actor clipboard data requires unique IDs and unused mapped IDs.");
                return actors;
            }
            modifier->IdsMapping.Add(id, newId);
        }

        // The clipboard allocation may include padding after the JSON payload.
        int32 jsonSize;
        stream.ReadInt32(&jsonSize);
        if (jsonSize <= 0 || static_cast<uint32>(jsonSize) > stream.GetLength() - stream.GetPosition())
        {
            LOG_ERROR("Level", "Invalid actor clipboard JSON size.");
            return actors;
        }
        Json::Document values;
        values.Parse(reinterpret_cast<const char*>(stream.GetPositionHandle()), jsonSize);
        if (values.HasParseError() || !values.IsArray() || values.Size() != static_cast<uint32>(count))
        {
            LOG_ERROR("Level", "Invalid actor clipboard JSON or object count.");
            return actors;
        }

        Dictionary<UID, UID> parents;
        for (int32 index = 0; index < count; index++)
        {
            const auto& value = values[index];
            UID         id;
            UID         mappedId;
            if (!value.IsObject() || !value.HasMember("ID") || !value["ID"].IsString() || value["ID"].GetStringLength() != 32 ||
                !UID::Parse(value["ID"].GetStringAnsiView(), id) || !modifier->IdsMapping.TryGet(id, mappedId) || mappedId != newIds[index])
            {
                LOG_ERROR("Level", "Actor clipboard ID does not match its header.");
                return actors;
            }
            const bool invalidLayer     = value.HasMember("Layer") && (!value["Layer"].IsUint() || value["Layer"].GetUint() > 31);
            const bool invalidName      = value.HasMember("Name") && !value["Name"].IsString();
            const bool invalidTransform = value.HasMember("Transform") && !value["Transform"].IsObject();
            if (invalidLayer || invalidName || invalidTransform)
            {
                LOG_ERROR("Level", "Invalid actor clipboard fields.");
                return actors;
            }
            const auto prefab       = value.FindMember("PrefabID");
            const auto prefabObject = value.FindMember("PrefabObjectID");
            if (prefab != value.MemberEnd() || prefabObject != value.MemberEnd())
            {
                UID        prefabId;
                UID        objectId;
                const bool validPrefab = prefab != value.MemberEnd() && prefab->value.IsString() && prefab->value.GetStringLength() == 32 && UID::Parse(prefab->value.GetStringAnsiView(), prefabId);
                const bool validObject = prefabObject != value.MemberEnd() && prefabObject->value.IsString() && prefabObject->value.GetStringLength() == 32 && UID::Parse(prefabObject->value.GetStringAnsiView(), objectId);
                if (!validPrefab || !prefabId.IsValid() || !validObject || !objectId.IsValid())
                {
                    LOG_ERROR("Level", "Invalid actor clipboard prefab link.");
                    return actors;
                }
            }
            else
            {
                if (!value.HasMember("TypeName") || !value["TypeName"].IsString() || !value.HasMember("TypeID") || !value["TypeID"].IsUint())
                {
                    LOG_ERROR("Level", "Missing actor clipboard type.");
                    return actors;
                }
                const ScriptingTypeHandle type = Scripting::FindScriptingType(value["TypeName"].GetStringAnsiView());
                if (!type || !Actor::TypeInitializer.IsAssignableFrom(type) || Scene::TypeInitializer.IsAssignableFrom(type))
                {
                    LOG_ERROR("Level", "Unsupported actor clipboard type.");
                    return actors;
                }
            }
            if (value.HasMember("ParentID"))
            {
                const auto& parentId = value["ParentID"];
                UID         parent;
                if (!parentId.IsString() || parentId.GetStringLength() != 32 || !UID::Parse(parentId.GetStringAnsiView(), parent))
                {
                    LOG_ERROR("Level", "Invalid actor clipboard parent ID.");
                    return actors;
                }
                modifier->IdsMapping.TryGet(parent, parent);
                parents.Add(mappedId, parent);
            }
        }

        // Check the remapped hierarchy before spawning any objects.
        for (const UID& id : newIds)
        {
            UID   parent = id;
            int32 depth  = 0;
            while (parents.TryGet(parent, parent))
            {
                if (++depth > count)
                {
                    LOG_ERROR("Level", "Actor clipboard hierarchy contains a cycle.");
                    return actors;
                }
            }
        }

        SceneObjectsFactory::Context context(modifier.Value);
        List<SceneObject*>           sceneObjects(count);
        auto*                        prevIdMapping = Scripting::ObjectsLookupIdMapping.Get();
        Scripting::ObjectsLookupIdMapping.Set(&modifier->IdsMapping);

        // Register every object first, so references can resolve in either direction.
        for (int32 index = 0; index < count; index++)
        {
            SceneObject* obj   = SceneObjectsFactory::Spawn(context, values[index]);
            Actor*       actor = TypeTryCast<Actor>(obj);
            if (!actor || TypeIs<Scene>(actor))
            {
                Scripting::ObjectsLookupIdMapping.Set(prevIdMapping);
                LOG_ERROR("Level", "Failed to create actor from clipboard data.");
                if (obj)
                {
                    obj->DeleteObjectNow();
                }
                for (Actor* created : actors)
                {
                    created->DeleteObjectNow();
                }
                actors.Clear();
                return actors;
            }
            if (!actor->IsRegistered())
            {
                actor->RegisterObject();
            }
            sceneObjects.Add(actor);
            actors.Add(actor);
        }

        // Use the actual remapped IDs and exclude parents outside a copied prefab subtree.
        SceneObjectsFactory::PrefabSyncData prefabSyncData(sceneObjects, values, modifier.Value);
        SceneObjectsFactory::SetupPrefabInstances(context, prefabSyncData);
        for (auto& instance : context.Instances)
        {
            const UID    objectId = JsonTools::GetGuid(values[instance.RootIndex], "PrefabObjectID");
            SceneObject* original = instance.Prefab->GetDefaultInstance(objectId);
            if (original && original->GetParent())
            {
                UID     parentId = original->GetParent()->GetPrefabObjectID();
                Prefab* prefab   = instance.Prefab;
                UID     nestedPrefabId;
                do
                {
                    instance.IdsMapping[parentId]  = UID::Empty;
                    modifier->IdsMapping[parentId] = UID::Empty;
                    if (!prefab->GetNestedObject(parentId, nestedPrefabId, parentId))
                    {
                        break;
                    }
                    prefab = AssetContent::Load<Prefab>(nestedPrefabId);
                } while (prefab);
            }
        }
        for (int32 index = 0; index < actors.Count(); index++)
        {
            SceneObjectsFactory::Deserialize(context, actors[index], values[index]);
        }
        Scripting::ObjectsLookupIdMapping.Set(prevIdMapping);

        List<Actor*> roots;
        for (Actor* actor : actors)
        {
            if (actor->m_Parent && usedIds.Contains(actor->m_Parent->GetID()))
            {
                continue;
            }
            roots.Add(actor);
            Actor* parent = pasteParent;
            if (!parent)
            {
                parent = actor->m_Parent;
            }
            if (!parent || !parent->GetScene())
            {
                parent = Level::GetScene(0);
            }
            // Link without SetParent: initialization and editor notifications must wait
            // until all roots and their references have been restored.
            if (actor->m_Parent != parent)
            {
                if (actor->m_Parent)
                {
                    actor->m_Parent->Children.RemoveKeepOrder(actor);
                }
                actor->m_Parent = parent;
                parent->Children.Add(actor);
            }
        }
        for (Actor* root : roots)
        {
            if (!root->HasPrefabLink() || root->m_IsPrefabRoot)
            {
                continue;
            }

            // A copied child can still be the root of a nested prefab.
            Prefab* prefab   = AssetContent::Load<Prefab>(root->GetPrefabID());
            UID     objectId = root->GetPrefabObjectID();
            UID     nestedPrefabId;
            while (prefab && prefab->GetNestedObject(objectId, nestedPrefabId, objectId))
            {
                prefab = AssetContent::Load<Prefab>(nestedPrefabId);
                if (prefab && prefab->GetRootObjectId() == objectId)
                {
                    root->LinkPrefab(nestedPrefabId, objectId);
                    break;
                }
            }
            if (!root->m_IsPrefabRoot)
            {
                root->BreakPrefabLink();
                continue;
            }

            List<Actor*> children;
            SceneQuery::GetAllActors(root, children);
            for (Actor* child : children)
            {
                if (!child->HasPrefabLink())
                {
                    continue;
                }
                prefab   = AssetContent::Load<Prefab>(child->GetPrefabID());
                objectId = child->GetPrefabObjectID();
                while (prefab && prefab->GetNestedObject(objectId, nestedPrefabId, objectId))
                {
                    if (nestedPrefabId == root->GetPrefabID())
                    {
                        child->LinkPrefab(nestedPrefabId, objectId);
                        break;
                    }
                    prefab = AssetContent::Load<Prefab>(nestedPrefabId);
                }
                if (child->GetPrefabID() != root->GetPrefabID())
                {
                    child->BreakPrefabLink();
                }
            }
        }

        for (Actor* root : roots)
        {
            root->InitializeHierarchy();
        }
        for (Actor* root : roots)
        {
            root->OnTransformChanged();
        }
        for (Actor* root : roots)
        {
            SceneBeginData beginData;
            root->BeginPlay(&beginData);
            beginData.OnDone();
            Level::CallActorEvent(Level::ActorEventType::OnActorSpawned, root, nullptr);
        }
        return actors;
    }

    void Actor::SetLayer(int32 layerIndex)
    {
        layerIndex = Math::Clamp(layerIndex, 0, 31);
        if (layerIndex == m_Layer)
            return;
        m_Layer = layerIndex;
        OnLayerChanged();
    }

    void Actor::SetLayerRecursive(int32 layerIndex)
    {
        layerIndex = Math::Clamp(layerIndex, 0, 31);
        for (const auto& child : Children)
            child->SetLayerRecursive(layerIndex);
        if (layerIndex == m_Layer)
            return;
        m_Layer = layerIndex;
        OnLayerChanged();
    }

    const String& Actor::GetLayerName() const
    {
        return String::Empty;// Level::Layers[_layer];
    }

    void Actor::SetLayerName(const StringView& value)
    {
        if (m_Name == value)
            return;
        m_Name = value;
        if (GetScene())
            Level::CallActorEvent(Level::ActorEventType::OnActorNameChanged, this, nullptr);
    }

    void Actor::SetLayerNameRecursive(const StringView& value)
    {
        /*for (int32 i = 0; i < 32; i++)
        {
            if (Level::Layers[i] == value)
            {
                SetLayerRecursive(i);
                return;
            }
        }*/
        LOG_WARNING("Level", "Unknown layer name '{0}'", value);
    }

    void Actor::SetName(const StringView& value)
    {
        if (m_Name == value)
        {
            return;
        }

        m_Name = value;
        if (GetScene())
        {
            Level::CallActorEvent(Level::ActorEventType::OnActorNameChanged, this, nullptr);
        }
    }

    Actor* Actor::GetChild(int32 index) const
    {
        if (index < 0 || index >= Children.Count())
        {
            LOG_ERROR("Level", "GetChild index {0} is out of range {1}", index, Children.Count());
            return nullptr;
        }
        return Children[index];
    }

    Actor* Actor::GetChild(const StringView& name) const
    {
        for (int32 i = 0; i < Children.Count(); i++)
        {
            auto e = Children.Get()[i];
            if (e->GetName() == name)
                return e;
        }
        return nullptr;
    }

    Actor* Actor::GetChild(const CLRClass* type) const
    {
        if (type == nullptr)
        {
            return nullptr;
        }

        if (type->IsInterface())
        {
            for (auto child : Children)
            {
                if (child->GetClass()->HasInterface(type))
                {
                    return child;
                }
            }
        }
        else
        {
            for (auto child : Children)
            {
                if (child->GetClass()->IsSubClassOf(type))
                {
                    return child;
                }
            }
        }
        return nullptr;
    }


    Actor* Actor::FindActor(const StringView& name) const
    {
        Actor* result = nullptr;
        if (m_Name == name)
        {
            result = const_cast<Actor*>(this);
        }
        else
        {
            for (int32 i = 0; i < Children.Count(); i++)
            {
                result = Children[i]->FindActor(name);
                if (result)
                {
                    break;
                }
            }
        }

        return result;
    }

    Actor* Actor::FindActor(const CLRClass* type, bool activeOnly) const
    {
        if (type == nullptr)
        {
            return nullptr;
        }
        
        if (activeOnly && !m_IsActive)
        {
            return nullptr;
        }

        if ((GetClass()->IsSubClassOf(type) || GetClass()->HasInterface(type)))
        {
            return const_cast<Actor*>(this);
        }

        for (auto child : Children)
        {
            const auto actor = child->FindActor(type, activeOnly);
            if (actor)
                return actor;
        }
        return nullptr;
    }

    Actor* Actor::FindActor(const CLRClass* type, const StringView& name) const
    {
        if (type == nullptr)
        {
            return nullptr;
        }

        if ((GetClass()->IsSubClassOf(type) || GetClass()->HasInterface(type)) && m_Name == name)
        {
            return const_cast<Actor*>(this);
        }

        for (auto child : Children)
        {
            const auto actor = child->FindActor(type, name);
            if (actor)
            {
                return actor;
            }
        }
        return nullptr;
    }

    void Actor::DestroyChildren(float timeLeft)
    {
        PROFILE_CPU();
        List<Actor*> children = Children;
        const bool useGameTime = timeLeft > Math::ZeroTolerance;
        for (Actor* child : children)
        {
            child->SetParent(nullptr, false, false);
            child->DeleteObject(timeLeft, useGameTime);
        }
    }

    void Actor::SetIsActive(bool value)
    {
        if (value != GetIsActive())
        {
            m_IsActive = value;
            OnActiveChanged();
        }
    }

    void Actor::SetStaticFlags(StaticMask flags) 
    { 
        if (m_StaticFlags == flags)
        {
            return;
        }
        m_StaticFlags = flags; 
        OnStaticFlagsChanged();
    }

    void Actor::SetStaticFlag(StaticMask flag, bool value)
    {
        if (EnumHasAnyFlags(m_StaticFlags, flag) != value)
        {
            m_StaticFlags = value ? EnumAddFlags(m_StaticFlags, flag) : EnumRemoveFlags(m_StaticFlags, flag);
            OnStaticFlagsChanged();
        }
    }

    void Actor::SetTransform(const Transform& value)
    {
        if (value.IsNanOrInfinity())
        {
            LOG_ERROR("Level", "set transform value is nan");
            return;
        }

        if (!(Float3::NearEqual(m_Transform.Translation, value.Translation) &&
            Quaternion::NearEqual(m_Transform.Orientation, value.Orientation, ACTOR_ORIENTATION_EPSILON) &&
            Float3::NearEqual(m_Transform.Scale, value.Scale)))
        {
            if (m_Parent)
                m_Parent->m_Transform.WorldToLocal(value, m_LocalTransform);
            else
                m_LocalTransform = value;
            OnTransformChanged();
        }
    }

    void Actor::SetPosition(const Float3& value)
    {
        if (value.IsNanOrInfinity())
        {
            LOG_ERROR("Level", "set position value is nan");
            return;
        }

        if (!Float3::NearEqual(m_Transform.Translation, value))
        {
            if (m_Parent)
                m_LocalTransform.Translation = m_Parent->m_Transform.WorldToLocal(value);
            else
                m_LocalTransform.Translation = value;
            OnTransformChanged();
        }
    }

    void Actor::SetOrientation(const Quaternion& value)
    {
        if (value.IsNanOrInfinity())
        {
            LOG_ERROR("Level", "set quaternion value is nan");
            return;
        }

        if (!Quaternion::NearEqual(m_Transform.Orientation, value, ACTOR_ORIENTATION_EPSILON))
        {
            if (m_Parent)
                m_Parent->m_Transform.WorldToLocal(value, m_LocalTransform.Orientation);
            else
                m_LocalTransform.Orientation = value;
            OnTransformChanged();
        }
    }

    void Actor::SetScale(const Float3& value)
    {
        if (value.IsNanOrInfinity())
        {
            LOG_ERROR("Level", "set scale value is nan");
            return;
        }

        if (!Float3::NearEqual(m_Transform.Scale, value))
        {
            if (m_Parent)
                Float3::Divide(value, m_Parent->m_Transform.Scale, m_LocalTransform.Scale);
            else
                m_LocalTransform.Scale = value;
            OnTransformChanged();
        }
    }

    Matrix Actor::GetRotation() const
    {
        Matrix result;
        Matrix::RotationQuaternion(m_Transform.Orientation, result);
        return result;
    }

    void Actor::SetRotation(const Matrix& value)
    {
        Quaternion orientation;
        Quaternion::RotationMatrix(value, orientation);
        SetOrientation(orientation);
    }

    void Actor::SetForward(const Float3& value)
    {
        ENGINE_ASSERT(!value.IsNanOrInfinity());

        Quaternion orientation;
        if (Float3::Dot(value, Float3::Up) >= 0.999f)
        {
            Quaternion::RotationAxis(Float3::Left, Math::HALF_PI, orientation);
        }
        else
        {
            const Float3 right = Float3::Cross(value, Float3::Up);
            const Float3 up = Float3::Cross(right, value);
            Quaternion::LookRotation(value, up, orientation);
        }
        SetOrientation(orientation);
    }

    bool Actor::IntersectsItself(const Ray& ray, float& distance, Float3& normal)
    {
        return m_Box.Intersects(ray, distance, normal);
    }

    void Actor::ResetLocalTransform()
    {
        SetLocalTransform(Transform::Identity);
    }

    void Actor::SetLocalTransform(const Transform& value)
    {
        if (value.IsNanOrInfinity())
        {
            LOG_ERROR("Level", "set transform value is nan");
            return;
        }
        if (!(Float3::NearEqual(m_LocalTransform.Translation, value.Translation) &&
            Quaternion::NearEqual(m_LocalTransform.Orientation, value.Orientation, ACTOR_ORIENTATION_EPSILON) &&
            Float3::NearEqual(m_LocalTransform.Scale, value.Scale)))
        {
            m_LocalTransform = value;
            OnTransformChanged();
        }
    }

    void Actor::SetLocalPosition(const Float3& value)
    {
        if (value.IsNanOrInfinity())
        {
            LOG_ERROR("Level", "set position value is nan");
            return;
        }
        if (!Float3::NearEqual(m_LocalTransform.Translation, value))
        {
            m_LocalTransform.Translation = value;
            OnTransformChanged();
        }
    }

    void Actor::SetLocalQuaternion(const Quaternion& value)
    {
        if (value.IsNanOrInfinity())
        {
            LOG_ERROR("Level", "set quaternion value is nan");
            return;
        }

        Quaternion v = value;
        v.Normalize();
        if (!Quaternion::NearEqual(m_LocalTransform.Orientation, v, ACTOR_ORIENTATION_EPSILON))
        {
            m_LocalTransform.Orientation = v;
            OnTransformChanged();
        }
    }

    void Actor::SetLocalScale(const Float3& value)
    {
        if (value.IsNanOrInfinity())
        {
            LOG_ERROR("Level", "set scale value is nan");
            return;
        }

        if (!Float3::NearEqual(m_LocalTransform.Scale, value))
        {
            m_LocalTransform.Scale = value;
            OnTransformChanged();
        }
    }

    void Actor::GetWorldToLocalMatrix(Matrix& worldToLocal) const
    {
        GetLocalToWorldMatrix(worldToLocal);
        worldToLocal.Invert();
    }

    void Actor::GetLocalToWorldMatrix(Matrix& localToWorld) const
    {
#if 0
        _transform.GetWorld(localToWorld);
#else
        m_LocalTransform.GetWorld(localToWorld);
        if (m_Parent)
        {
            Matrix parentToWorld;
            m_Parent->GetLocalToWorldMatrix(parentToWorld);
            localToWorld = localToWorld * parentToWorld;
        }
#endif
    }

    void Actor::InitializeHierarchy()
    {
        Initialize();

        /*for (int32 i = 0; i < Scripts.Count(); i++)
            Scripts[i]->Initialize();*/

        for (int32 i = 0; i < Children.Count(); i++)
        {
            Children[i]->InitializeHierarchy();
        }
    }

    void Actor::OnEnable()
    {
        m_IsEnabled = true;
    }

    void Actor::OnDisable()
    {
        m_IsEnabled = false;
    }

    void Actor::SetSceneInHierarchy(Scene* scene)
    {
        m_Scene = scene;

        for (int32 i = 0; i < Children.Count(); i++)
        {
            Children[i]->SetSceneInHierarchy(scene);
        }
    }

    void Actor::OnEnableInHierarchy()
    {
        if (IsActiveInHierarchy() && GetScene() && !m_IsEnabled)
        {
            OnEnable();

            for (int32 i = 0; i < Children.Count(); i++)
            {
                Children[i]->OnEnableInHierarchy();
            }
        }
    }

    void Actor::OnDisableInHierarchy()
    {
        if (IsActiveInHierarchy() && GetScene() && m_IsEnabled)
        {
            for (int32 i = 0; i < Children.Count(); i++)
            {
                Children[i]->OnDisableInHierarchy();
            }

            OnDisable();
        }
    }

    void Actor::OnTransformChanged()
    {
        ENGINE_ASSERT(!m_LocalTransform.IsNanOrInfinity());

        if (m_Parent)
        {
            m_Parent->m_Transform.LocalToWorld(m_LocalTransform, m_Transform);
        }
        else
        {
            m_Transform = m_LocalTransform;
        }

        for (auto child : Children)
        {
            child->OnTransformChanged();
        }
    }

    void Actor::OnActiveChanged()
    {
        const bool wasActiveInTree = IsActiveInHierarchy();
        m_IsActiveInHierarchy = m_IsActive && (m_Parent == nullptr || m_Parent->IsActiveInHierarchy());
        if (wasActiveInTree != IsActiveInHierarchy())
            OnActiveInTreeChanged();

        //if (GetScene())
        Level::CallActorEvent(Level::ActorEventType::OnActorActiveChanged, this, nullptr);
    }

    void Actor::OnActiveInTreeChanged()
    {
        if (IsDuringPlay() && GetScene())
        {
            if (IsActiveInHierarchy())
            {
                if (!m_IsEnabled)
                {
                    OnEnable();
                }
            }
            else if (m_IsEnabled)
            {
                OnDisable();
            }
        }

        for (auto child : Children)
        {
            if (child->GetIsActive() && child->m_IsActiveInHierarchy != m_IsActiveInHierarchy)
            {
                child->m_IsActiveInHierarchy = m_IsActiveInHierarchy;
                child->OnActiveInTreeChanged();
            }
        }
    }

    void Actor::OnStaticFlagsChanged()
    {
    }

    void Actor::OnLayerChanged()
    {
    }

    void Actor::Initialize()
    {
#if ENABLE_ASSERTION
        CHECK(!IsDuringPlay());
#endif

        // Cache
        if (m_Parent)
        {
            m_Scene = m_Parent->GetScene();
        }
        m_IsActiveInHierarchy = m_IsActive && (m_Parent == nullptr || m_Parent->IsActiveInHierarchy());

        /*// Use lazy creation for the managed instance, just register the object
        if (!IsRegistered())
            RegisterObject();*/
    }

    void Actor::BeginPlay(SceneBeginData* data)
    {
        m_IsDuringPlay = true;

        OnBeginPlay();

        // Update children
        for (int32 i = 0; i < Children.Count(); i++)
        {
            Actor* actor = Children.Get()[i];
            if (!actor->IsDuringPlay())
            {
                actor->BeginPlay(data);
            }
        }

        // Fire events for scripting
        if (IsActiveInHierarchy() && GetScene() && !m_IsEnabled)
        {
            OnEnable();
        }
    }

    void Actor::OnDeleteObject()
    {
        if (IsDuringPlay())
        {
            EndPlay();
        }
        else if (m_IsEnabled)
        {
            OnDisable();
        }

        // Notify the editor while the actor, its children, and scene are still valid.
        if (m_Scene)
        {
            Level::CallActorEvent(Level::ActorEventType::OnActorDeleted, this, nullptr);
        }
        while (Children.HasItems())
        {
            Children.Last()->DeleteObjectNow();
        }

        {
            Threading::ScopeLock lock(Level::GetScenesLock());
            if (m_Parent)
            {
                m_Parent->Children.RemoveKeepOrder(this);
                m_Parent = nullptr;
            }
            m_Scene = nullptr;
        }
        BreakPrefabLink();
        SceneObject::OnDeleteObject();
    }

    void Actor::EndPlay()
    {
        // Fire event for scripting
        if (IsActiveInHierarchy() && GetScene())
        {
            ENGINE_ASSERT(GetScene());
            OnDisable();
        }

        OnEndPlay();

        m_IsDuringPlay = false;

        // Call event deeper
        for (int32 i = 0; i < Children.Count(); i++)
        {
            Actor* actor = Children.Get()[i];
            if (actor->IsDuringPlay())
            {
                actor->EndPlay();
            }
        }
    }

    void Actor::LinkPrefab(const UID& prefabId, const UID& prefabObjectId)
    {
#if SE_EDITOR
        if (m_IsPrefabRoot)
        {
            Threading::ScopeLock lock(PrefabManager::PrefabsReferencesLocker);
            PrefabManager::PrefabsReferences[m_PrefabID].Remove(this);
        }
#endif
        SceneObject::LinkPrefab(prefabId, prefabObjectId);
        m_IsPrefabRoot = false;

        Prefab* prefab = AssetContent::Load<Prefab>(prefabId);
        if (!prefab)
        {
            SceneObject::BreakPrefabLink();
            LOG_WARNING("Level", "Failed to load prefab linked to the actor.");
        }
        else if (prefab->GetRootObjectId() == prefabObjectId)
        {
            m_IsPrefabRoot = true;
#if SE_EDITOR
            Threading::ScopeLock lock(PrefabManager::PrefabsReferencesLocker);
            PrefabManager::PrefabsReferences[m_PrefabID].Add(this);
#endif
        }
    }

    void Actor::BreakPrefabLink()
    {
#if SE_EDITOR
        if (m_IsPrefabRoot)
        {
            Threading::ScopeLock lock(PrefabManager::PrefabsReferencesLocker);
            PrefabManager::PrefabsReferences[m_PrefabID].Remove(this);
        }
#endif
        SceneObject::BreakPrefabLink();
        m_IsPrefabRoot = false;
        for (Actor* child : Children)
        {
            child->BreakPrefabLink();
        }
    }

    UID Actor::GetSceneObjectId() const
    {
        return GetID();
    }

    void Actor::SetParent(Actor* value, bool worldPositionsStays, bool canBreakPrefabLink)
    {
        if (m_Parent == value)
            return;
#if USE_EDITOR || !BUILD_RELEASE
        if (TypeIs<Scene>(this))
        {
            LOG_ERROR("Level", "Cannot change parent of the Scene. Use Level to manage scenes.");
            return;
        }
#endif

        // Peek the previous state
        const Transform prevTransform = m_Transform;
        const bool wasActiveInTree = IsActiveInHierarchy();
        const auto prevParent = m_Parent;
        const auto prevScene = m_Scene;
        const auto newScene = value ? value->m_Scene : nullptr;

        // Detect it actor is not in a game but new parent is already in a game (we should spawn it)
        const bool isBeingSpawned = !IsDuringPlay() && newScene && value->IsDuringPlay();

        // Actors system doesn't support editing scene hierarchy from multiple threads
        // if (!Threading::IsMainThread() && (IsDuringPlay() || isBeingSpawned))
        // {
        //     LOG_ERROR("Level", "Editing scene hierarchy is only allowed on a main thread.");
        //     return;
        // }

        // Handle changing scene (unregister from it)
        const bool isSceneChanging = prevScene != newScene;
        if (prevScene && isSceneChanging && wasActiveInTree)
        {
            OnDisableInHierarchy();
        }

        Level::GetScenesLock().Lock();

        // Unlink from the old one
        if (m_Parent)
        {
            m_Parent->Children.RemoveKeepOrder(this);
        }

        // Set value
        m_Parent = value;

        // Link to the new one
        if (m_Parent)
        {
            m_Parent->Children.Add(this);
        }

        // Sync scene change if need to
        if (isSceneChanging)
        {
            SetSceneInHierarchy(newScene);
        }

        Level::GetScenesLock().Unlock();

        // Cache flag
        m_IsActiveInHierarchy = m_IsActive && (m_Parent == nullptr || m_Parent->IsActiveInHierarchy());

        // Break prefab link for non-root prefab instance objects
        if (HasPrefabLink() && !m_IsPrefabRoot && IsDuringPlay() && canBreakPrefabLink)
        {
            BreakPrefabLink();
        }

        // Update the transform
        if (worldPositionsStays)
        {
            if (m_Parent)
            {
                m_Parent->m_Transform.WorldToLocal(prevTransform, m_LocalTransform);
            }
            else
            {
                m_LocalTransform = prevTransform;
            }
        }

        // Fire events
        // OnParentChanged();
        if (wasActiveInTree != IsActiveInHierarchy())
        {
            OnActiveInTreeChanged();
        }

        OnTransformChanged();

        if (newScene && isSceneChanging && !isBeingSpawned && IsActiveInHierarchy())
        {
            // Handle scene changing c.d. (register to the new one)
            OnEnableInHierarchy();
        }

        //if (_isDuringPlay)
        if (!isBeingSpawned)
        {
            Level::CallActorEvent(Level::ActorEventType::OnActorParentChanged, this, prevParent);
        }

        // Spawn
        if (isBeingSpawned)
        {
            ENGINE_ASSERT(m_Parent != nullptr && GetScene() != nullptr);

            // Fire events
            InitializeHierarchy();
            {
                SceneBeginData beginData;
                BeginPlay(&beginData);
                beginData.OnDone();
            }
            Level::CallActorEvent(Level::ActorEventType::OnActorSpawned, this, nullptr);
        }
    }

    void Actor::SetParent(Actor* value, bool canBreakPrefabLink)
    {
        SetParent(value, false, canBreakPrefabLink);
    }

    int32 Actor::GetOrderInParent() const
    {
        return m_Parent ? m_Parent->Children.Find((Actor*)this) : INVALID_INDEX;
    }

    void Actor::SetOrderInParent(int32 index)
    {
        if (!m_Parent)
        {
            return;
        }

        auto& parentChildren = m_Parent->Children;
        const int32 currentIndex = parentChildren.Find(this);
        ENGINE_ASSERT(currentIndex != INVALID_INDEX);

        if (currentIndex != index)
        {
            parentChildren.RemoveAtKeepOrder(currentIndex);
            if (index < 0 || index >= parentChildren.Count())
            {
                parentChildren.Add(this);
            }
            else
            {
                parentChildren.Insert(index, this);
            }

            // Fire event
            Level::CallActorEvent(Level::ActorEventType::OnActorOrderInParentChanged, this, nullptr);
        }
    }

    void Actor::Serialize(SerializeContext& context)
    {
        SceneObject::Serialize(context);

        SERIALIZE_GET_OTHER_OBJ(Actor, context.otherObj);
        const bool isPrefabDiff = other && HasPrefabLink();

        SERIALIZE_BIT_MEMBER(IsActive, m_IsActive);
        SERIALIZE_MEMBER(Name, m_Name);
        SERIALIZE_MEMBER(Transform, m_LocalTransform);
        SERIALIZE_MEMBER(StaticFlags, m_StaticFlags);
        // SERIALIZE(HideFlags);
        SERIALIZE_MEMBER(Layer, m_Layer);
        /*if (!other || Tags != other->Tags)
        {
            if (Tags.Count() == 1)
            {
                stream.JKEY("Tag");
                stream.String(Tags.Get()->ToString());
            }
            else
            {
                stream.JKEY("Tags");
                stream.StartArray();
                for (auto& tag : Tags)
                    stream.String(tag.ToString());
                stream.EndArray();
            }
        }*/

        if (isPrefabDiff)
        {
            // Keep instance deletions distinct from children added to the prefab since the last save.
            bool hasRemovedObjects = false;
            for (const Actor* prefabChild : other->Children)
            {
                const UID prefabObjectId = prefabChild->GetPrefabObjectID();
                bool      found          = false;
                for (const Actor* child : Children)
                {
                    if (child->GetPrefabObjectID() == prefabObjectId)
                    {
                        found = true;
                        break;
                    }
                }
                if (found)
                {
                    continue;
                }
                if (!hasRemovedObjects)
                {
                    context.stream.JKEY("RemovedObjects");
                    context.stream.StartArray();
                    hasRemovedObjects = true;
                }
                context.stream.UUID(prefabObjectId);
            }
            if (hasRemovedObjects)
            {
                context.stream.EndArray();
            }
        }
    }

    void Actor::Deserialize(DeserializeContext& context)
    {
        SceneObject::Deserialize(context);

        DESERIALIZE_BIT_MEMBER(IsActive, m_IsActive);
        DESERIALIZE_MEMBER(Name, m_Name);
        DESERIALIZE_MEMBER(Transform, m_LocalTransform);
        DESERIALIZE_MEMBER(StaticFlags, m_StaticFlags);
        // DESERIALIZE(HideFlags);
        DESERIALIZE_MEMBER(Layer, m_Layer);

        const auto member = SERIALIZE_FIND_MEMBER(context.stream, "ParentID");
        if (member != context.stream->MemberEnd())
        {
            UID parentId;
            {
                DeserializeContext::StreamScope scope(context, member->value);
                Serialization::Deserialize(context, parentId);
            }
            context.modifier->IdsMapping.TryGet(parentId, parentId);
            Actor* parent = TypeTryCast<Actor>(Scripting::TryFindObject(parentId));
            if (IsDuringPlay())
            {
                SetParent(parent, false, false);
            }
            else if (m_Parent != parent)
            {
                if (m_Parent)
                {
                    m_Parent->Children.RemoveKeepOrder(this);
                }
                m_Parent = parent;
                if (m_Parent)
                {
                    m_Parent->Children.Add(this);
                }
            }
        }

        // StaticFlags update - added StaticFlags::Navigation
        // [Deprecated on 17.05.2020, expires on 17.05.2021]
        /*if (modifier->EngineBuild < 6178 && (int32)_staticFlags == (1 + 2 + 4))
        {
            _staticFlags |= StaticFlags::Navigation;
        }

        const auto tag = stream.FindMember("Tag");
        if (tag != stream.MemberEnd())
        {
            if (tag->value.IsString() && tag->value.GetStringLength())
            {
                Tags.Clear();
                Tags.Add(Tags::Get(tag->value.GetText()));
            }
        }
        else
        {
            const auto tags = stream.FindMember("Tags");
            if (tags != stream.MemberEnd() && tags->value.IsArray())
            {
                Tags.Clear();
                for (rapidjson::SizeType i = 0; i < tags->value.Size(); i++)
                {
                    auto& e = tags->value[i];
                    if (e.IsString() && e.GetStringLength())
                        Tags.Add(Tags::Get(e.GetText()));
                }
            }
        }*/

        UID prefabId;
        if (JsonTools::GetGuidIfValid(prefabId, *context.stream, "PrefabID"))
        {
            LinkPrefab(prefabId, m_PrefabObjectID);
        }
    }
} // namespace SE
