
#include <Runtime/Resource/Assets/Materials/MaterialInstance.h>

#include <Runtime/Core/Serialization/Json.h>
#include <Runtime/Core/Serialization/MemoryReadStream.h>
#include <Runtime/Core/Serialization/MemoryWriteStream.h>
#include <Runtime/Core/Thread/Threading.h>
#include <Runtime/Resource/Assets/Materials/Material.h>
#include <Runtime/Resource/Factories/BinaryAssetFactory.h>
#include <Runtime/Utilities/Variant.h>

#if SE_EDITOR
#include <Runtime/Core/Serialization/JsonWriters.hpp>
#endif

namespace SE
{
    BINARY_ASSET_FACTORY(MaterialInstance, true);

    MaterialInstance::MaterialInstance(const SpawnParams& params, const AssetInfo* info) : MaterialBase(params, info)
    {
    }

    Material* MaterialInstance::GetVariantSource() const
    {
        if (!IsReady())
        {
            return nullptr;
        }
        MaterialBase* parent = m_BaseMaterial;
        while (parent->IsMaterialInstance())
        {
            parent = static_cast<MaterialInstance*>(parent)->GetBaseMaterial();
        }
        return parent->IsGraphShader() ? nullptr : static_cast<Material*>(parent);
    }

    String MaterialInstance::GetVariantSelection(const StringView& group) const
    {
        Material* root = GetVariantSource();
        if (!root)
        {
            return String::Empty;
        }

        Threading::ScopeLock lock(root->Locker);
        for (int32 index = 0; index < m_Variants.Count(); index++)
        {
            if (m_Variants[index].name == group)
            {
                return m_Variants[index].value;
            }
        }
        return String::Empty;
    }

    bool MaterialInstance::SetVariantSelection(const StringView& group, const StringView& member)
    {
        Material* root = GetVariantSource();
        if (!root)
        {
            return false;
        }

        Threading::ScopeLock lock(root->Locker);
        for (const ShaderMacroGroup& declaration : root->m_VariantGroups)
        {
            if (declaration.Name != group || !declaration.Members.Contains(member))
            {
                continue;
            }
            m_VariantOverrides[declaration.Name] = String(member);
            OnBaseVariantsChanged();
            return true;
        }
        return false;
    }

    bool MaterialInstance::IsVariantOverridden(const StringView& group) const
    {
        Material* root = GetVariantSource();
        if (!root)
        {
            return false;
        }

        Threading::ScopeLock lock(root->Locker);
        return m_VariantOverrides.ContainsKey(group);
    }

    bool MaterialInstance::ClearVariantOverride(const StringView& group)
    {
        Material* root = GetVariantSource();
        if (!root)
        {
            return false;
        }

        Threading::ScopeLock lock(root->Locker);
        if (!m_VariantOverrides.Remove(group))
        {
            return false;
        }
        OnBaseVariantsChanged();
        return true;
    }

    void MaterialInstance::OnBaseSet()
    {
        Threading::ScopeLock lock(m_BaseMaterial->Locker);
        ENGINE_ASSERT(m_BaseMaterial->IsLoaded());

        m_BaseMaterial->AddReference();
        m_BaseMaterial->OnUnloadedEvent.Bind<MaterialInstance, &MaterialInstance::OnBaseUnloaded>(this);
        m_BaseMaterial->ParamsChanged.Bind<MaterialInstance, &MaterialInstance::OnBaseParamsChanged>(this);
        m_BaseMaterial->VariantsChanged.Bind<MaterialInstance, &MaterialInstance::OnBaseVariantsChanged>(this);
        OnBaseVariantsChanged();

        // Sync parameters with the base parameters to ensure all data is valid for rendering (constants offset and resource register)
        MaterialParams& baseParams = m_BaseMaterial->Params;
        Params.m_VersionHash = 0;
        if (Params.Count() != baseParams.Count())
        {
            // Params changed
            OnBaseParamsChanged();
            return;
        }
        for (int32 i = 0; i < Params.Count(); i++)
        {
            MaterialParameter& param = Params[i];
            MaterialParameter& baseParam = baseParams[i];

            if (param.GetParameterID() != baseParam.GetParameterID() || param.GetParameterType() != baseParam.GetParameterType())
            {
                // Params changed
                OnBaseParamsChanged();
                return;
            }

            if (!IsGraphShader() && param.GetTypeName() != baseParam.GetTypeName())
            {
                OnBaseParamsChanged();
                return;
            }

            if (baseParam.m_EnumValues.HasItems() && !baseParam.m_EnumValues.Contains(param._asInteger))
            {
                OnBaseParamsChanged();
                return;
            }

            param.m_IsPublic   = baseParam.m_IsPublic;
            param.m_Name       = baseParam.m_Name;
            param.m_Group      = baseParam.m_Group;
            param.m_ShaderName = baseParam.m_ShaderName;
            param.m_TypeName   = baseParam.m_TypeName;
            param.m_EnumNames  = baseParam.m_EnumNames;
            param.m_EnumValues = baseParam.m_EnumValues;
        }

        // Params are valid
        Params.m_VersionHash = baseParams.m_VersionHash;
        ParamsChanged();
    }

    void MaterialInstance::OnBaseUnset()
    {
        m_BaseMaterial->RemoveReference();
        m_BaseMaterial->OnUnloadedEvent.Unbind<MaterialInstance, &MaterialInstance::OnBaseUnloaded>(this);
        m_BaseMaterial->ParamsChanged.Unbind<MaterialInstance, &MaterialInstance::OnBaseParamsChanged>(this);
        m_BaseMaterial->VariantsChanged.Unbind<MaterialInstance, &MaterialInstance::OnBaseVariantsChanged>(this);
    }

    void MaterialInstance::OnBaseUnloaded(Asset* p)
    {
        // Keep the parent and saved overrides across a reload. Readiness follows the parent;
        // its next ParamsChanged notification reconciles the new parameters.
        ParamsChanged();
    }

    void MaterialInstance::OnBaseVariantsChanged()
    {
        // The parent has already resolved its ancestors. Only local selections override it.
        m_Variants = m_BaseMaterial->GetVariants();
        int32 unmatched = m_VariantOverrides.Count();
        for (int32 index = 0; index < m_Variants.Count(); index++)
        {
            ShaderVariant& selection = m_Variants[index];
            if (const String* value = m_VariantOverrides.TryGet(selection.name))
            {
                selection.value = *value;
                unmatched--;
            }
        }
        if (unmatched > 0 && m_BaseMaterial->IsReady() && !IsGraphShader())
        {
            LOG_WARNING("Render", "Material instance '{0}' retains {1} variant overrides for missing groups.", ToString(), unmatched);
        }
        VariantsChanged();
    }

    void MaterialInstance::OnBaseParamsChanged()
    {
        Threading::ScopeLock lock(Locker);

        // Skip if version has not been changed and the hash is the same
        auto baseParams = &m_BaseMaterial->Params;
        if (Params.GetVersionHash() == baseParams->GetVersionHash())
            return;

        //LOG(Info, "Updating material instance params \'{0}\' (base: \'{1}\')", ToString(), _baseMaterial->ToString());

        // Cache previous parameters
        MaterialParams oldParams;
        Params.Clone(oldParams);

        // Get the newest parameters
        baseParams->Clone(Params);

        // New file-material fields inherit until explicitly overridden. Preserve Graph's existing defaults.
        for (auto& param : Params)
            param.SetIsOverride(IsGraphShader() && param.IsPublic());

        // Copy previous parameters values
        for (int32 i = 0; i < oldParams.Count(); i++)
        {
            const MaterialParameter& oldParam = oldParams[i];
            MaterialParameter* param = Params.Get(oldParam.GetParameterID());
            if (param)
            {
                // Check type
                if (oldParam.GetParameterType() == param->GetParameterType() && oldParam.GetTypeName() == param->GetTypeName())
                {
                    // Restore value
                    const Variant value = oldParam.GetValue();
                    const MaterialParameterSetResult result = param->TrySetValue(value);
                    if (result == MaterialParameterSetResult::Success)
                    {
                        param->SetIsOverride(oldParam.GetIsOverride());
                    }
                    else if (result == MaterialParameterSetResult::InvalidEnumValue && oldParam.GetIsOverride())
                    {
                        LOG_WARNING("Render", "Removed enum value for '{0}' in '{1}', inheriting the parent value.", param->GetName(), ToString());
                    }
                }
                else
                {
                    LOG_INFO("Render", "Param {0} changed type from {1}", param->ToString(), oldParam.ToString());
                }
            }
        }

        ParamsChanged();
    }

    bool MaterialInstance::IsMaterialInstance() const
    {
        return true;
    }

#if SE_EDITOR

    void MaterialInstance::GetReferences(List<UID>& output) const
    {
        // Base
        MaterialBase::GetReferences(output);

        if (m_BaseMaterial)
        {
            output.Add(m_BaseMaterial->GetID());
        }
    }

#endif

    const MaterialInfo& MaterialInstance::GetInfo() const
    {
        if (m_BaseMaterial)
            return m_BaseMaterial->GetInfo();

        static MaterialInfo EmptyInfo;
        return EmptyInfo;
    }

    GPUShader* MaterialInstance::GetShader() const { return m_BaseMaterial ? m_BaseMaterial->GetShader() : nullptr; }

    bool MaterialInstance::IsReady() const
    {
        return IsLoaded() && m_BaseMaterial && m_BaseMaterial->IsReady();
    }

    DrawPass MaterialInstance::GetDrawModes() const
    {
        if (m_BaseMaterial)
            return m_BaseMaterial->GetDrawModes();
        return DrawPass::None;
    }

    bool MaterialInstance::CanUseLightmap() const
    {
        return m_BaseMaterial && m_BaseMaterial->CanUseLightmap();
    }

    bool MaterialInstance::CanUseInstancing(InstancingHandler& handler) const
    {
        return m_BaseMaterial && m_BaseMaterial->CanUseInstancing(handler);
    }

    void MaterialInstance::Bind(BindParameters& params)
    {
        if (!IsReady())
            return;
        auto lastLink = params.paramsLink;
        MaterialParamsLink link;
        link.This = &Params;
        if (lastLink)
        {
            while (lastLink->Down)
                lastLink = lastLink->Down;
            lastLink->Down = &link;
        }
        else
        {
            params.paramsLink = &link;
        }
        link.Up = lastLink;
        link.Down = nullptr;

        const ShaderVariants* previousVariants = params.materialVariants;
        if (!previousVariants)
        {
            params.materialVariants = &m_Variants;
        }
        m_BaseMaterial->Bind(params);
        params.materialVariants = previousVariants;

        if (lastLink)
        {
            lastLink->Down = nullptr;
        }
        else
        {
            params.paramsLink = nullptr;
        }
    }

    Asset::LoadResult MaterialInstance::load()
    {
        // Get main chunk
        auto chunk0 = GetChunk(0);
        if (chunk0 == nullptr || !chunk0->IsValid())
            return LoadResult::MissingDataChunk;
        MemoryReadStream headerStream(chunk0->Get(), chunk0->Size());

        // Load base material
        UID baseMaterialId;
        headerStream.Read(baseMaterialId);
        auto baseMaterial = AssetContent::LoadAsync<MaterialBase>(baseMaterialId);

        // Load parameters
        if (Params.Load(&headerStream))
            return LoadResult::InvalidData;

        m_VariantOverrides.Clear();
        if (const StorageChunk* chunk = GetChunk(1))
        {
            if (!chunk->IsValid())
            {
                return LoadResult::MissingDataChunk;
            }
            Json::Document overrides;
            overrides.Parse(reinterpret_cast<const char*>(chunk->Get()), chunk->Size());
            if (overrides.HasParseError() || !overrides.IsObject())
            {
                return LoadResult::InvalidData;
            }
            for (auto entry = overrides.MemberBegin(); entry != overrides.MemberEnd(); ++entry)
            {
                if (!entry->value.IsString() || entry->name.GetStringLength() == 0 || entry->value.GetStringLength() == 0)
                {
                    return LoadResult::InvalidData;
                }
                const String group = entry->name.GetText();
                if (m_VariantOverrides.ContainsKey(group))
                {
                    return LoadResult::InvalidData;
                }
                m_VariantOverrides.Add(group, entry->value.GetText());
            }
        }

        if (baseMaterial && baseMaterial->WaitForLoaded())
        {
            m_BaseMaterial = baseMaterial;
            OnBaseSet();
        }
        else
        {
            // Clear parameters if has no material loaded
            m_BaseMaterial = nullptr;
            m_Variants.Clear();
            VariantsChanged();
            Params.Dispose();
            ParamsChanged();
        }

        return LoadResult::Ok;
    }

    void MaterialInstance::Unload(bool isReloading)
    {
        if (m_BaseMaterial)
        {
            OnBaseUnset();
            m_BaseMaterial = nullptr;
        }
        m_VariantOverrides.Clear();
        m_Variants.Clear();
        VariantsChanged();
        Params.Dispose();
    }

    AssetChunksFlag MaterialInstance::GetChunksToPreload() const
    {
        return GET_CHUNK_FLAG(0) | GET_CHUNK_FLAG(1);
    }

    void MaterialInstance::SetBaseMaterial(MaterialBase* baseMaterial)
    {
        if (baseMaterial != nullptr && !baseMaterial->WaitForLoaded())
        {
            LOG_WARNING("Render", "Cannot set base material of {0} to {1} because it failed to load.", ToString(), baseMaterial->ToString());
            return;
        }

        Threading::ScopeLock lock(Locker);

        if (baseMaterial == m_BaseMaterial)
            return;

        // Prevent recursion
        auto mi = TypeCast<MaterialInstance>(baseMaterial);
        while (mi)
        {
            if (mi == this)
            {
                LOG_ERROR("Render","Cannot set base material of {0} to {1} because it's recursive.", ToString(), baseMaterial->ToString());
                return;
            }
            mi = TypeCast<MaterialInstance>(mi->GetBaseMaterial());
        }

        // A different parent owns a different set of parameter and variant declarations.
        m_VariantOverrides.Clear();
        Params.Dispose();

        // Set new value
        if (m_BaseMaterial)
        {
            OnBaseUnset();
        }
        m_BaseMaterial = baseMaterial;
        if (baseMaterial)
        {
            OnBaseSet();
        }
        else
        {
            m_Variants.Clear();
            VariantsChanged();
        }
    }

    ShaderProgramInstance* MaterialInstance::GetProgram() { return IsReady() ? m_BaseMaterial->GetProgram() : nullptr; }

#if SE_EDITOR

    bool MaterialInstance::Save(const StringView& path)
    {
        // Validate state
        if (!IsVirtual() && !WaitForLoaded())
        {
            LOG_ERROR("Render","Asset loading failed. Cannot save it.");
            return false;
        }
        if (IsVirtual() && path.IsEmpty())
        {
            LOG_ERROR("Render","To save virtual asset asset you need to specify the target asset path location.");
            return false;
        }

        Threading::ScopeLock lock(Locker);

        // Save instance data
        MemoryWriteStream stream(512);
        {
            // Save base material ID
            const UID baseMaterialId = m_BaseMaterial ? m_BaseMaterial->GetID() : UID::Empty;
            stream.Write(baseMaterialId);

            // Save parameters
            Params.Save(&stream);
        }
        SetChunk(0, ToSpan(stream.GetHandle(), stream.GetPosition()));

        // Write an empty object when clearing the last override so an old chunk cannot restore it.
        if (m_VariantOverrides.HasItems() || HasChunk(1))
        {
            Json::StringBuffer selections;
            CompactJsonWriter selectionsWriter(selections);
            JsonWriter& writer = selectionsWriter;
            writer.StartObject();
            for (const auto& selection : m_VariantOverrides)
            {
                writer.Key(selection.Key);
                writer.String(selection.Value);
            }
            writer.EndObject();
            SetChunk(1, ToSpan(reinterpret_cast<const byte*>(selections.GetString()), static_cast<int32>(selections.GetSize())));
            if (!HasChunkLoaded(1))
            {
                return false;
            }
        }

        // Setup asset data
        AssetInitData data;
        data.SerializedVersion = GetSerializedVersion();

        // Save data
        const bool saveResult = path.HasChars() ? SaveAsset(path, data) : SaveAsset(data, true);
        if (!saveResult)
        {
            LOG_ERROR("Render","Cannot save \'{0}\'", ToString());
            return false;
        }

        return true;
    }
    
#endif
} // SE
