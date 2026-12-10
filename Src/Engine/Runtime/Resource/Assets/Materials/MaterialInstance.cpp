
#include "MaterialInstance.h"

#include "Runtime/Utilities/Variant.h"
#include "Runtime/Resource/Factories/BinaryAssetFactory.h"
#include "Runtime/Core/Serialization/MemoryReadStream.h"
#include "Runtime/Core/Serialization/MemoryWriteStream.h"
#include "Runtime/Core/Thread/Threading.h"

namespace SE
{
    BINARY_ASSET_FACTORY(MaterialInstance, true);

    MaterialInstance::MaterialInstance(const SpawnParams& params, const AssetInfo* info) : MaterialBase(params, info)
    {
    }

    void MaterialInstance::OnBaseSet()
    {
        Threading::ScopeLock lock(m_BaseMaterial->Locker);
        ENGINE_ASSERT(m_BaseMaterial->IsLoaded());

        m_BaseMaterial->AddReference();
        m_BaseMaterial->OnUnloadedEvent.Bind<MaterialInstance, &MaterialInstance::OnBaseUnloaded>(this);
        m_BaseMaterial->ParamsChanged.Bind<MaterialInstance, &MaterialInstance::OnBaseParamsChanged>(this);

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

            param.m_IsPublic = baseParam.m_IsPublic;
            param.m_Name       = baseParam.m_Name;
            param.m_ShaderName = baseParam.m_ShaderName;
            param.m_TypeName   = baseParam.m_TypeName;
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
    }

    void MaterialInstance::OnBaseUnloaded(Asset* p)
    {
        // Keep the parent and saved overrides across a reload. Readiness follows the parent;
        // its next ParamsChanged notification reconciles the new parameters.
        ParamsChanged();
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
                    if (param->TrySetValue(value) == MaterialParameterSetResult::Success)
                    {
                        param->SetIsOverride(oldParam.GetIsOverride());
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
        //ENGINE_ASSERT(IsReady());
        //ENGINE_ASSERT(_baseMaterial->Params.GetVersionHash() == Params.GetVersionHash());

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

        m_BaseMaterial->Bind(params);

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

        if (baseMaterial && baseMaterial->WaitForLoaded())
        {
            m_BaseMaterial = baseMaterial;
            OnBaseSet();
        }
        else
        {
            // Clear parameters if has no material loaded
            m_BaseMaterial = nullptr;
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
        Params.Dispose();
    }

    AssetChunksFlag MaterialInstance::GetChunksToPreload() const
    {
        return GET_CHUNK_FLAG(0);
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

        // Release previous parameters
        Params.Dispose();

        // Set new value
        if (m_BaseMaterial)
        {
            OnBaseUnset();
        }
        m_BaseMaterial = baseMaterial;
        if (baseMaterial)
        {
            m_BaseMaterial = baseMaterial;
            OnBaseSet();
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
