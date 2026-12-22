
#include "SceneObject.h"

#include "Actor.h"
#include "Runtime/Core/Serialization/Serialization.h"
#include "Prefabs/Prefab.h"
#include "Runtime/Resource/AssetContent.h"

namespace SE
{
	void SceneBeginData::OnDone()
	{

	}

	SceneObject::SceneObject(const SpawnParams& params) : ScriptingObject(params),
		m_Parent(nullptr)
		, m_PrefabID(UID::Empty)
		, m_PrefabObjectID(UID::Empty), m_IsDuringPlay(false)
	{

	}

	SceneObject::~SceneObject()
	{
	}

	void SceneObject::LinkPrefab(const UID& prefabId, const UID& prefabObjectId)
	{
		ASSERT(prefabId.IsValid());

		// Link
		m_PrefabID = prefabId;
		m_PrefabObjectID = prefabObjectId;
	}

	void SceneObject::BreakPrefabLink()
	{
		// Invalidate link
		m_PrefabID = UID::Empty;
		m_PrefabObjectID = UID::Empty;
	}

	String SceneObject::GetNamePath(StringView separatorChar) const
	{
		return String::Empty;
	}

	void SceneObject::Serialize(SerializeContext& context)
	{
		SERIALIZE_GET_OTHER_OBJ(SceneObject, context.otherObj);

		context.stream.JKEY("ID");
		context.stream.UUID(GetID());

		if (other && HasPrefabLink())
		{
			context.stream.JKEY("PrefabID");
			context.stream.UUID(m_PrefabID);

			context.stream.JKEY("PrefabObjectID");
			context.stream.UUID(m_PrefabObjectID);
		}
		else
		{
			context.stream.JKEY("TypeName");
			context.stream.String(GetScriptType().Fullname);

			context.stream.JKEY("TypeID");
			context.stream.Uint(GetType());
		}

		if (m_Parent)
		{
			context.stream.JKEY("ParentID");
			context.stream.UUID(m_Parent->GetID());
		}

/*#if !COMPILE_WITHOUT_CSHARP
		// Handle C# objects data serialization
		if (EnumHasAnyFlags(Flags, ObjectFlags::IsManagedType))
		{
			stream.JKEY("V");
			if (other)
			{
				ManagedSerialization::SerializeDiff(stream, GetOrCreateManagedInstance(), other->GetOrCreateManagedInstance());
			}
			else
			{
				ManagedSerialization::Serialize(stream, GetOrCreateManagedInstance());
			}
		}
#endif

		// Handle custom scripting objects data serialization
		if (EnumHasAnyFlags(Flags, ObjectFlags::IsCustomScriptingType))
		{
			stream.JKEY("D");
			_type.Module->SerializeObject(stream, this, other);
		}*/
	}

	void SceneObject::Deserialize(DeserializeContext& context)
	{
		// _id is deserialized by Actor/Script impl
		// _parent is deserialized by Actor/Script impl
		// _prefabID is deserialized by Actor/Script impl
		DESERIALIZE_MEMBER(PrefabObjectID, m_PrefabObjectID);

/*#if !COMPILE_WITHOUT_CSHARP
		// Handle C# objects data serialization
		if (EnumHasAnyFlags(Flags, ObjectFlags::IsManagedType))
		{
			auto* const v = SERIALIZE_FIND_MEMBER(stream, "V");
			if (v != stream.MemberEnd() && v->value.IsObject() && v->value.MemberCount() != 0)
			{
				ManagedSerialization::Deserialize(v->value, GetOrCreateManagedInstance());
			}
		}
#endif

		// Handle custom scripting objects data serialization
		if (EnumHasAnyFlags(Flags, ObjectFlags::IsCustomScriptingType))
		{
			auto* const v = SERIALIZE_FIND_MEMBER(stream, "D");
			if (v != stream.MemberEnd() && v->value.IsObject() && v->value.MemberCount() != 0)
			{
				_type.Module->DeserializeObject(v->value, this, modifier);
			}
		}*/
	}

    bool Serialization::ShouldSerializeRef(const SceneObject* v, const SceneObject* other)
    {
        bool result = v != other;
        if (result && v && other && v->HasPrefabLink() && other->HasPrefabLink())
        {
            // Special case when saving reference to prefab object and the objects are different but the point to the same prefab object
            // In that case, skip saving reference as it's defined in prefab (will be populated via IdsMapping during deserialization)
            result = v->GetPrefabObjectID() != other->GetPrefabObjectID();
        }
        return result;
    }

    bool Serialization::ShouldSerialize(const SceneObject* v, const void* otherObj)
	{
		return !otherObj || v != (SceneObject*)otherObj;
	}

    bool Serialization::Serialize(SerializeContext& context, SceneObject* obj)
    {
        context.stream.StartObject();

        // Serialize prefab instances with diff detection
        if (obj->HasPrefabLink())
        {
            // Load prefab
            auto prefab = AssetContent::Load<Prefab>(obj->GetPrefabID());
            if (prefab)
            {
                // Request the prefab to be deserialized to the default instance (used for comparison to generate a diff)
                prefab->GetDefaultInstance();

                // Get prefab object instance from the prefab
                SceneObject* prefabObject;
                if (prefab->ObjectsCache.TryGet(obj->GetPrefabObjectID(), prefabObject))
                {
                    // Serialize modified properties compared with the default object from prefab
                    SerializeContext::ObjectScope scope(context, prefabObject);
                    obj->Serialize(context);
                    context.stream.EndObject();
                    return true;
                }
                else
                {
                    LOG_WARNING("Level", "Missing object {1} in prefab {0}.", prefab->ToString(), obj->GetPrefabObjectID());
                }
            }
            else
            {
                LOG_WARNING("Level", "Missing prefab {0}.", obj->GetPrefabID());
            }
        }

        // Serialize modified properties compared with the default class object
        {
            const void*                   defaultInstance = obj->GetTypeInfo()->GetDefaultInstance();
            SerializeContext::ObjectScope scope(context, defaultInstance);
            obj->Serialize(context);
        }

        context.stream.EndObject();
        return !obj->HasPrefabLink();
    }

    void Serialization::Deserialize(DeserializeContext& context, SceneObject* v)
    {

    }
} // SE
