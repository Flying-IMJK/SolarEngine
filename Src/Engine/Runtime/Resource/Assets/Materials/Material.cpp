
#include <Runtime/Resource/Assets/Materials/Material.h>

#include <Runtime/Core/Encoding.h>
#include <Runtime/Core/Platform/FileSystem.h>
#include <Runtime/Core/Serialization/MemoryReadStream.h>
#include <Runtime/Core/Serialization/MemoryWriteStream.h>
#include <Runtime/Core/Serialization/Json.h>
#include <Runtime/Core/Thread/Threading.h>
#include <Runtime/Core/Types/Collections/Dictionary.h>

#include <Runtime/Graphics/Base/GPUUtils.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/Shaders/GPUShader.h>
#include <Runtime/Render/Assets/Material/MaterialShader.h>
#include <Runtime/Resource/Assets/Materials/ShaderCacheManager.h>
#include <Runtime/Resource/Factories/BinaryAssetFactory.h>
#include <Runtime/ShaderCompilation/ShaderCompileTypes.h>
#include <Runtime/Utilities/Variant.h>

#if SE_EDITOR
#include <Runtime/Core/Serialization/JsonWriters.hpp>
#include <Runtime/Resource/Assets/Materials/Generator/MaterialGenerator.h>
#include "Runtime/Graph/ShaderGraph.h"
#endif

namespace SE
{
    BINARY_ASSET_FACTORY(Material, false);

    Material::Material(const SpawnParams& params, const AssetInfo* info) : MaterialBase(params, info)
    {
        Platform::MemoryClear(&m_ShaderHeader, sizeof(m_ShaderHeader));
    }

    Material::~Material() { Unload(false); }

    uint32 Material::GetSerializedVersion() const { return ShaderStorage::Header::Version; }

    bool Material::IsMaterialInstance() const { return false; }

    String Material::GetVariantSelection(const StringView& group) const
    {
        Threading::ScopeLock lock(Locker);
        if (IsLoaded() && !IsGraphShader())
        {
            for (int32 index = 0; index < m_Variants.Count(); index++)
            {
                if (m_Variants[index].name == group)
                {
                    return m_Variants[index].value;
                }
            }
        }
        return String::Empty;
    }

    bool Material::SetVariantSelection(const StringView& group, const StringView& member)
    {
        Threading::ScopeLock lock(Locker);
        if (!IsLoaded() || !IsReady() || IsGraphShader())
        {
            return false;
        }
        
        for (const ShaderMacroGroup& declaration : m_VariantGroups)
        {
            if (declaration.Name != group || !declaration.Members.Contains(member))
            {
                continue;
            }
            
            for (int32 index = 0; index < m_Variants.Count(); index++)
            {
                if (m_Variants[index].name == group)
                {
                    m_Variants[index].value = String(member);
                    VariantsChanged();
                    return true;
                }
            }
        }
        return false;
    }

    const MaterialInfo& Material::GetInfo() const
    {
        if (m_MaterialShader)
        {
            return m_MaterialShader->GetInfo();
        }

        static MaterialInfo EmptyInfo;
        return EmptyInfo;
    }

    GPUShader* Material::GetShader() const { return m_MaterialShader ? m_MaterialShader->GetShader() : nullptr; }

    bool Material::IsReady() const
    {
        return m_MaterialShader && m_MaterialShader->IsReady();
    }

    DrawPass Material::GetDrawModes() const
    {
        if (m_MaterialShader)
        {
            return m_MaterialShader->GetDrawModes();
        }
        return DrawPass::None;
    }

    bool Material::CanUseLightmap() const
    {
        return m_MaterialShader && m_MaterialShader->CanUseLightmap();
    }

    bool Material::CanUseInstancing(InstancingHandler& handler) const
    {
        return m_MaterialShader && m_MaterialShader->CanUseInstancing(handler);
    }

    void Material::Bind(BindParameters& params)
    {
        // Editor selection changes and render binding share this owner's lock; cached Programs stay alive.
        Threading::ScopeLock lock(Locker);
        if (!IsReady())
        {
            return;
        }

        MaterialParamsLink* lastLink = params.paramsLink;
        MaterialParamsLink link;
        link.This = &Params;
        if (lastLink)
        {
            while (lastLink->Down)
            {
                lastLink = lastLink->Down;
            }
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
        m_MaterialShader->Bind(params);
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

    ShaderProgramInstance* Material::GetProgram() { return IsReady() ? m_MaterialShader->GetProgram() : nullptr; }

#if SE_EDITOR

    namespace
    {
        void OnGeneratorError(ShaderGraph<>::Node* node, ShaderGraphBox* box, const StringView& text)
        {
            LOG_ERROR("Resource", "Material error: {0} (Node:{1}:{2}, Box:{3})", text, node ? node->Type : -1, node ? node->ID : -1, box ? box->ID : -1);
        }
    }

#endif

    void Material::SyncShaderParameters(const List<MaterialParameterDeclaration>& declarations)
    {
        MaterialParams previous;
        Params.Clone(previous);
        Params.Resize(0);
        Params.EnsureCapacity(declarations.Count(), false);

        for (const MaterialParameterDeclaration& declaration : declarations)
        {
            MaterialParameterType type;
            switch (declaration.Type)
            {
                case ShaderParameterType::Bool:
                    type = MaterialParameterType::Bool;
                    break;
                case ShaderParameterType::Integer:
                case ShaderParameterType::Enum:
                    type = MaterialParameterType::Integer;
                    break;
                case ShaderParameterType::Float:
                    type = MaterialParameterType::Float;
                    break;
                case ShaderParameterType::Vector2:
                    type = MaterialParameterType::Vector2;
                    break;
                case ShaderParameterType::Vector3:
                    type = MaterialParameterType::Vector3;
                    break;
                case ShaderParameterType::Vector4:
                    type = MaterialParameterType::Vector4;
                    break;
                case ShaderParameterType::Color:
                    type = MaterialParameterType::Color;
                    break;
                case ShaderParameterType::Matrix:
                    type = MaterialParameterType::Matrix;
                    break;
                case ShaderParameterType::Texture:
                    type = MaterialParameterType::Texture;
                    break;
                case ShaderParameterType::CubeTexture:
                    type = MaterialParameterType::CubeTexture;
                    break;
                default:
                    ENGINE_UNREACHABLE_CODE();
                    continue;
            }

            MaterialParameter& parameter = Params.AddOne();
            parameter.m_Type             = type;
            parameter.m_Name             = declaration.Name;
            parameter.m_Group            = declaration.Group;
            parameter.m_ShaderName       = declaration.ShaderName;
            parameter.m_TypeName         = declaration.TypeName;
            parameter.m_EnumNames        = declaration.EnumNames;
            parameter.m_EnumValues       = declaration.EnumValues;
            parameter.m_IsPublic         = true;
            parameter.m_Override         = true;
            if (type == MaterialParameterType::Bool)
            {
                uint32 value = 0;
                Platform::MemoryCopy(&value, declaration.DefaultValue.Get(), sizeof(value));
                parameter._asBool = value != 0;
            }
            else if (declaration.GetValueSize() != 0)
                Platform::MemoryCopy(parameter.AsData, declaration.DefaultValue.Get(), declaration.GetValueSize());

            for (const MaterialParameter& old : previous)
            {
                if (old.m_ShaderName == declaration.ShaderName && old.m_Type == type && old.m_TypeName == declaration.TypeName)
                {
                    parameter.m_ParamId = old.m_ParamId;
                    const MaterialParameterSetResult result = parameter.TrySetValue(old.GetValue());
                    if (result == MaterialParameterSetResult::Success)
                    {
                        parameter.m_Override = old.m_Override;
                    }
                    else if (result == MaterialParameterSetResult::InvalidEnumValue)
                    {
                        LOG_WARNING("Resource", "Removed enum value for '{0}' in '{1}', using the shader default.", parameter.GetName(), ToString());
                    }
                    break;
                }
            }
        }
        Params.UpdateHash();
    }

    Asset::LoadResult Material::load()
    {
        ENGINE_ASSERT(m_MaterialShader == nullptr);
        StorageChunk* materialParamsChunk;

        // Wait for the GPU Device to be ready (eg. case when loading material before GPU init)
#define IS_GPU_NOT_READY() (GPUDevice::instance == nullptr || GPUDevice::instance->GetState() != GPUDevice::DeviceState::Ready)
        if (!Threading::IsMainThread() && IS_GPU_NOT_READY())
        {
            int32 timeout = 1000;
            while (IS_GPU_NOT_READY() && timeout-- > 0)
            {
                Platform::Sleep(1);
            }
            if (IS_GPU_NOT_READY())
            {
                return LoadResult::InvalidData;
            }
        }
#undef IS_GPU_NOT_READY

#if SE_EDITOR
        UnregisterForShaderReloads(this);
#endif

        bool needsParameterImport = false;
        if (!IsGraphShader())
        {
            Dictionary<StringID, MaterialParameter*> parametersByPath;
            Params.Dispose();
            if (HasChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS))
            {
                if (!LoadChunks(GET_CHUNK_FLAG(SHADER_FILE_CHUNK_MATERIAL_PARAMS)))
                {
                    return LoadResult::MissingDataChunk;
                }
                const StorageChunk* chunk = GetChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS);
                MemoryReadStream    stream(chunk->Get(), chunk->Size());
                if (Params.Load(&stream))
                {
                    LOG_ERROR("Resource", "Invalid file material parameters; reimport '{0}'.", ToString());
                    return LoadResult::InvalidData;
                }
                // Reimport retains IDs and values until recompilation supplies the new declarations.
                needsParameterImport = Params.HasItems();
                for (MaterialParameter& parameter : Params)
                {
                    parametersByPath.Add(parameter.m_ShaderName, &parameter);
                }
            }

            m_Variants.Clear();
            m_VariantGroups.Clear();
            if (HasChunk(SHADER_FILE_CHUNK_MATERIAL_VARIANTS))
            {
                if (!LoadChunks(GET_CHUNK_FLAG(SHADER_FILE_CHUNK_MATERIAL_VARIANTS)))
                {
                    return LoadResult::MissingDataChunk;
                }
                const StorageChunk* chunk = GetChunk(SHADER_FILE_CHUNK_MATERIAL_VARIANTS);
                Json::Document settings;
                settings.Parse(reinterpret_cast<const char*>(chunk->Get()), chunk->Size());
                if (settings.HasParseError() || !settings.IsObject())
                {
                    return LoadResult::InvalidData;
                }
                const auto groups = settings.FindMember("groups");
                const auto selections = settings.FindMember("selections");
                if (groups == settings.MemberEnd() || !groups->value.IsObject() || selections == settings.MemberEnd() || !selections->value.IsObject())
                {
                    return LoadResult::InvalidData;
                }
                for (auto entry = groups->value.MemberBegin(); entry != groups->value.MemberEnd(); ++entry)
                {
                    if (!entry->value.IsArray())
                    {
                        return LoadResult::InvalidData;
                    }
                    ShaderMacroGroup group;
                    group.Name = entry->name.GetText();
                    for (auto member = entry->value.Begin(); member != entry->value.End(); ++member)
                    {
                        if (!member->IsString())
                        {
                            return LoadResult::InvalidData;
                        }
                        group.Members.Add(member->GetText());
                    }
                    group.DefaultMember = group.Members.HasItems() ? group.Members[0] : String::Empty;
                    m_VariantGroups.Add(group);
                }
                String error;
                if (!ShaderVariantPlanner::ValidateGroups(m_VariantGroups, error))
                {
                    LOG_ERROR("Resource", "{0}: invalid material variant settings. {1}", ToString(), error);
                    return LoadResult::InvalidData;
                }
                for (auto selection = selections->value.MemberBegin(); selection != selections->value.MemberEnd(); ++selection)
                {
                    if (!selection->value.IsString())
                    {
                        return LoadResult::InvalidData;
                    }
                    m_Variants.Add(ShaderVariant(selection->name.GetText(), selection->value.GetText()));
                }
                const auto savedGroups = settings.FindMember("parameterGroups");
                if (savedGroups != settings.MemberEnd())
                {
                    if (!savedGroups->value.IsObject())
                    {
                        return LoadResult::InvalidData;
                    }
                    needsParameterImport = false;
                    for (auto entry = savedGroups->value.MemberBegin(); entry != savedGroups->value.MemberEnd(); ++entry)
                    {
                        MaterialParameter* parameter = nullptr;
                        if (!entry->value.IsString() || !parametersByPath.TryGet(StringID(entry->name.GetText()), parameter) || !parameter->m_Group.IsEmpty())
                        {
                            return LoadResult::InvalidData;
                        }
                        parameter->m_Group = entry->value.GetText();
                    }
                }
                const auto enums = settings.FindMember("parameterEnums");
                if (enums != settings.MemberEnd())
                {
                    if (!enums->value.IsObject())
                    {
                        return LoadResult::InvalidData;
                    }
                    for (auto entry = enums->value.MemberBegin(); entry != enums->value.MemberEnd(); ++entry)
                    {
                        MaterialParameter* parameter = nullptr;
                        if (!entry->value.IsObject() || !parametersByPath.TryGet(StringID(entry->name.GetText()), parameter) ||
                            parameter->m_Type != MaterialParameterType::Integer || parameter->m_EnumValues.HasItems())
                        {
                            return LoadResult::InvalidData;
                        }
                        for (auto option = entry->value.MemberBegin(); option != entry->value.MemberEnd(); ++option)
                        {
                            if (!option->value.IsInt())
                            {
                                return LoadResult::InvalidData;
                            }
                            parameter->m_EnumNames.Add(option->name.GetText());
                            parameter->m_EnumValues.Add(option->value.GetInt());
                        }
                        if (!parameter->m_EnumValues.Contains(parameter->_asInteger))
                        {
                            LOG_ERROR("Resource", "Invalid saved enum value for '{0}' in '{1}'.", parameter->GetName(), ToString());
                            return LoadResult::InvalidData;
                        }
                    }
                }
            }
        }

        // Special case for Null renderer
        if (IsNullRenderer())
        {
            if (needsParameterImport)
            {
                LOG_ERROR("Resource", "Missing material parameter groups; reimport '{0}' with rendering enabled.", ToString());
                return LoadResult::InvalidData;
            }
            // Hack loading
            MemoryReadStream shaderCacheStream(nullptr, 0);
            m_MaterialShader = MaterialShader::CreateDummy(shaderCacheStream, m_ShaderHeader.Material.Info);
            if (m_MaterialShader == nullptr)
            {
                LOG_WARNING("Resource", "Cannot load material.");
                return LoadResult::Failed;
            }
            materialParamsChunk = GetChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS);
            if (IsGraphShader() && materialParamsChunk != nullptr && materialParamsChunk->IsValid())
            {
                MemoryReadStream materialParamsStream(materialParamsChunk->Get(), materialParamsChunk->Size());
                if (Params.Load(&materialParamsStream))
                {
                    LOG_WARNING("Resource", "Cannot load material parameters.");
                    return LoadResult::Failed;
                }
            }
            else if (IsGraphShader())
            {
                Params.Dispose();
            }

#if SE_EDITOR
            if (!Save())
            {
                return LoadResult::Failed;
            }
#endif
            VariantsChanged();
            ParamsChanged();
            return LoadResult::Ok;
        }

        // Generate the current ShaderArtifact source from the authored graph when needed.
#if SE_EDITOR
        const bool generateSource = IsGraphShader() && (!HasChunk(SHADER_FILE_CHUNK_SOURCE) || HasDependenciesModified());
        if (generateSource)
        {
            auto              lock = storage->Lock();
            MaterialGenerator generator;
            generator.Error.Bind(&OnGeneratorError);
            LOG_INFO("Resource", "Generating ShaderArtifact material '{0}'...", ToString());

            // Load or create material surface
            MaterialLayer* layer;
            if (HasChunk(SHADER_FILE_CHUNK_VISJECT_SURFACE))
            {
                // Load graph
                if (!LoadChunks(GET_CHUNK_FLAG(SHADER_FILE_CHUNK_VISJECT_SURFACE)))
                {
                    LOG_WARNING("Resource", "Cannot load \'{0}\' data from chunk {1}.", ToString(), SHADER_FILE_CHUNK_VISJECT_SURFACE);
                    return LoadResult::Failed;
                }

                // Get stream with graph data
                auto             surfaceChunk = GetChunk(SHADER_FILE_CHUNK_VISJECT_SURFACE);
                MemoryReadStream stream(surfaceChunk->Get(), surfaceChunk->Size());

                // Load layer
                layer = MaterialLayer::Load(GetID(), &stream, m_ShaderHeader.Material.Info, ToString());
            }
            else
            {
                // Create default layer
                layer = MaterialLayer::CreateDefault(GetID());

                // Create surface chunk
                auto surfaceChunk = GetOrCreateChunk(SHADER_FILE_CHUNK_VISJECT_SURFACE);
                if (surfaceChunk == nullptr)
                {
                    return LoadResult::MissingDataChunk;
                }

                // Save layer to the chunk data
                MemoryWriteStream stream(512);
                layer->Graph.Save(&stream, false);
                surfaceChunk->Data.Copy(stream.GetHandle(), stream.GetPosition());
            }
            if (!layer)
            {
                return LoadResult::InvalidData;
            }
            layer->FeaturesFlags    = m_ShaderHeader.Material.Info.FeaturesFlags;
            layer->UsageFlags       = m_ShaderHeader.Material.Info.UsageFlags;
            layer->Domain           = m_ShaderHeader.Material.Info.Domain;
            layer->BlendMode        = m_ShaderHeader.Material.Info.BlendMode;
            layer->ShadingModel     = m_ShaderHeader.Material.Info.ShadingModel;
            layer->MaskThreshold    = m_ShaderHeader.Material.Info.MaskThreshold;
            layer->OpacityThreshold = m_ShaderHeader.Material.Info.OpacityThreshold;
            generator.AddLayer(layer);

            // Get chunk with material parameters
            materialParamsChunk = GetOrCreateChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS);
            if (materialParamsChunk == nullptr)
            {
                return LoadResult::MissingDataChunk;
            }
            materialParamsChunk->Data.Release();

            // Generate material source code and metadata
            MemoryWriteStream source(64 * 1024);
            MaterialInfo      info = m_ShaderHeader.Material.Info;
            if (!generator.Generate(source, info, materialParamsChunk->Data))
            {
                LOG_ERROR("Resource", "Cannot generate material source code for \'{0}\'. Please see log for more info.", ToString());
                return LoadResult::Failed;
            }

            // Update asset dependencies
            ClearDependencies();
            for (auto& asset : generator.Assets)
            {
                if (TypeAs<MaterialBase>(asset) /* || IsOfType<MaterialFunction>(asset)*/)
                {
                    AddDependency(asset.As<BinaryAsset>());
                }
            }

#if BUILD_DEBUG && SE_EDITOR
            // Dump generated material source to the temporary file
            BinaryModule::Locker.Lock();
            source.SaveToFile(Globals::ProjectCacheFolder / TEXT("material.txt"));
            BinaryModule::Locker.Unlock();
#endif

            // The generator appends a NUL that is not part of the JSON source string.
            Json::StringBuffer sourceDescription;
            CompactJsonWriter  writer(sourceDescription);
            writer.StartObject();
            writer.JKEY("inlineCode");
            writer.Bool(true);
            writer.JKEY("source");
            writer.String(reinterpret_cast<const char*>(source.GetHandle()), source.GetPosition() - 1);
            writer.EndObject();

            StorageChunk* sourceChunk = GetOrCreateChunk(SHADER_FILE_CHUNK_SOURCE);
            if (!sourceChunk)
            {
                return LoadResult::MissingDataChunk;
            }
            sourceChunk->Data.Copy(reinterpret_cast<const byte*>(sourceDescription.GetString()), static_cast<int32>(sourceDescription.GetSize()));
            Encoding::EncryptBytes(sourceChunk->Get(), sourceChunk->Size());

            // Clear shader cache
            for (int32 chunkIndex = 1; chunkIndex < 14; chunkIndex++)
            {
                ReleaseChunk(chunkIndex);
            }

            // Setup shader header
            m_ShaderHeader.Material.GraphVersion = MATERIAL_GRAPH_VERSION;
            m_ShaderHeader.Material.Info         = info;
        }

#endif

        if (HasChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS) && 
            !HasChunkLoaded(SHADER_FILE_CHUNK_MATERIAL_PARAMS) && 
            !LoadChunks(GET_CHUNK_FLAG(SHADER_FILE_CHUNK_MATERIAL_PARAMS)))
        {
            return LoadResult::Failed;
        }

        // Load material parameters
        materialParamsChunk = GetChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS);
        if (IsGraphShader() && materialParamsChunk != nullptr && materialParamsChunk->IsValid())
        {
            MemoryReadStream materialParamsStream(materialParamsChunk->Get(), materialParamsChunk->Size());
            if (Params.Load(&materialParamsStream))
            {
                LOG_WARNING("Resource", "Cannot load material parameters.");
                return LoadResult::Failed;
            }
        }
        else if (IsGraphShader())
        {
            Params.Dispose();
        }

#if SE_EDITOR
        if (generateSource)
        {
            // Save only after Params has consumed the generated parameter chunk.
            if (!Save())
            {
                LOG_ERROR("Resource", "Cannot save \'{0}\'", ToString());
                return LoadResult::Failed;
            }

            // Invalidate shader cache
            ShaderCacheManager::RemoveCache(GetID());
        }
#endif

        // Both graph and file materials own their compiled GPUShader and use the material asset's cache.
        ShaderCacheResult shaderCache;
        const bool hasShader = LoadShaderCache(shaderCache);
        RegisterForShaderReloads(this, shaderCache);
        if (!hasShader)
        {
            LOG_ERROR("Resource", "Cannot load '{0}' shader cache.", ToString());
            return LoadResult::Failed;
        }

#if SE_EDITOR
        // Graph keeps its original cache publication point; file materials first consume their parameters.
        if (IsGraphShader() && shaderCache.reCompilation && !SaveShaderCache(shaderCache))
        {
            return LoadResult::Failed;
        }
#endif

        if (!IsGraphShader())
        {
            if (shaderCache.reCompilation)
            {
                m_ShaderHeader.Material.Info.Domain = shaderCache.MaterialInfo.Domain;
                m_ShaderHeader.Material.Info.BlendMode = shaderCache.MaterialInfo.BlendMode;
                m_ShaderHeader.Material.Info.ShadingModel = shaderCache.MaterialInfo.ShadingModel;
                m_ShaderHeader.Material.Info.CullMode = shaderCache.MaterialInfo.CullMode;
                m_VariantGroups = MoveTemp(shaderCache.MaterialInfo.MaterialVariantGroups);
                SyncShaderParameters(shaderCache.Parameters);
            }
            else if (needsParameterImport)
            {
                LOG_ERROR("Resource", "Missing material parameter groups; reimport '{0}'.", ToString());
                return LoadResult::InvalidData;
            }

            ShaderVariants currentSelections;
            for (const ShaderMacroGroup& group : m_VariantGroups)
            {
                String member = group.DefaultMember;
                for (int32 index = 0; index < m_Variants.Count(); index++)
                {
                    if (m_Variants[index].name == group.Name)
                    {
                        member = m_Variants[index].value;
                        break;
                    }
                }
                currentSelections.Add(ShaderVariant(group.Name, member));
            }
            m_Variants = MoveTemp(currentSelections);
        }

        MemoryReadStream shaderCacheStream(shaderCache.Data.Get(), shaderCache.Data.Length());
#if GPU_ENABLE_RESOURCE_NAMING
        const StringView name(GetPath());
#else
        const StringView name;
#endif
        MaterialShader* materialShader = MaterialShader::Create(name, shaderCacheStream, m_ShaderHeader.Material.Info);
        if (!materialShader)
        {
            LOG_WARNING("Resource", "Cannot load material.");
            return LoadResult::Failed;
        }

#if SE_EDITOR
        bool saved = true;
        if (IsGraphShader())
        {
            saved = Save();
        }
        else if (shaderCache.reCompilation)
        {
            // Project cache timestamps must follow the asset that owns these parameters and CPU configuration.
            saved = (ShaderStorage::GetCachingMode() == ShaderStorage::CachingMode::AssetInternal || Save()) && SaveShaderCache(shaderCache);
        }
        if (!saved)
        {
            Delete(materialShader);
            return LoadResult::Failed;
        }
#endif
        m_MaterialShader = materialShader;
        VariantsChanged();
        ParamsChanged();

        return LoadResult::Ok;
    }

    void Material::Unload(bool isReloading)
    {
        UnregisterForShaderReloads(this);
        Delete(m_MaterialShader);
        m_MaterialShader = nullptr;
        m_VariantGroups.Clear();
        m_Variants.Clear();
        VariantsChanged();
        Params.Dispose();
    }

    AssetChunksFlag Material::GetChunksToPreload() const
    {
        AssetChunksFlag result = 0;
        const auto cachingMode = ShaderStorage::GetCachingMode();
        if (cachingMode == ShaderStorage::CachingMode::AssetInternal && !IsNullRenderer())
        {
            result |= GET_CHUNK_FLAG(GetCacheChunkIndex());
        }

        result |= GET_CHUNK_FLAG(SHADER_FILE_CHUNK_MATERIAL_PARAMS);
        if (!IsGraphShader())
        {
            result |= GET_CHUNK_FLAG(SHADER_FILE_CHUNK_MATERIAL_VARIANTS);
        }
        return result;
    }

#if SE_EDITOR

    void Material::OnDependencyModified(BinaryAsset* asset)
    {
        BinaryAsset::OnDependencyModified(asset);

        if (IsGraphShader())
        {
            Reload();
        }
    }

    void Material::InitCompilationRequest(ShaderCompileRequest& request, StringAnsi& preamble)
    {
        // Base
        IShaderAsset::InitCompilationRequest(request, preamble);
        request.CompileMaterialParameter = !IsGraphShader();
        if (!IsGraphShader())
            return;
        // Ensure that this call is valid (material features switches may depend on target compilation platform)
        ENGINE_ASSERT(request.Targets[0] != ShaderProfile::Unknown);

        // Prepare
        auto&      info                           = m_ShaderHeader.Material.Info;
        const bool isSurfaceOrTerrainOrDeformable = info.Domain == MaterialDomain::Surface || info.Domain == MaterialDomain::Terrain || info.Domain == MaterialDomain::Deformable;
        const bool useCustomData = info.ShadingModel == MaterialShadingModel::Subsurface;
        const bool useForward = ((info.Domain == MaterialDomain::Surface || info.Domain == MaterialDomain::Deformable) && info.BlendMode != MaterialBlendMode::Opaque) || info.Domain == MaterialDomain::Particle;
        const bool useTess = info.TessellationMode != TessellationMethod::None &&
                             GPUUtils::CanSupportTessellation(request.Targets[0]) && isSurfaceOrTerrainOrDeformable;

        const bool useDistortion =
                (info.Domain == MaterialDomain::Surface || info.Domain == MaterialDomain::Deformable || info.Domain == MaterialDomain::Particle) &&
                info.BlendMode != MaterialBlendMode::Opaque &&
                EnumHasAnyFlags(info.UsageFlags, MaterialUsage::UseRefraction) &&
                EnumHasNoneFlags(info.FeaturesFlags, MaterialFeatures::DisableDistortion);

        // @formatter:off
        static const char* Numbers[] =
        {
            "0","1","2","3","4","5","6","7","8","9","10",
            "11","12","13","14","15","16","17","18","19",
            "20","21","22","23","24","25","26","27","28",
            "29","30","31","32","33","34","35","36","37",
            "38","39","40","41","42","43","44","45","46",
            "47","48","49","50","51","52","53","54","55",
            "56","57","58","59","60","61","62","63","64",
            "65","66","67","68","69",
        };
        // @formatter:on

        const auto define = [&preamble](const char* pName, const char* pValue) {
            preamble += "#define ";
            preamble += pName;
            preamble += " ";
            preamble += pValue;
            preamble += "\n";
        };

        // Setup material definitions before loading the Slang module.
        define("MATERIAL_DOMAIN", Numbers[(int32)info.Domain]);
        define("MATERIAL_BLEND", Numbers[(int32)info.BlendMode]);
        define("MATERIAL_SHADING_MODEL", Numbers[(int32)info.ShadingModel]);
        define("MATERIAL_MASKED", Numbers[EnumHasAnyFlags(info.UsageFlags, MaterialUsage::UseMask) ? 1 : 0]);
        define("DECAL_BLEND_MODE", Numbers[(int32)info.DecalBlendingMode]);
        define("USE_EMISSIVE", Numbers[EnumHasAnyFlags(info.UsageFlags, MaterialUsage::UseEmissive) ? 1 : 0]);
        define("USE_NORMAL", Numbers[EnumHasAnyFlags(info.UsageFlags, MaterialUsage::UseNormal) ? 1 : 0]);
        define("USE_POSITION_OFFSET",
               Numbers[EnumHasAnyFlags(info.UsageFlags, MaterialUsage::UsePositionOffset) ? 1 : 0]);
        define("USE_VERTEX_COLOR", Numbers[EnumHasAnyFlags(info.UsageFlags, MaterialUsage::UseVertexColor) ? 1 : 0]);
        define("USE_DISPLACEMENT", Numbers[EnumHasAnyFlags(info.UsageFlags, MaterialUsage::UseDisplacement) ? 1 : 0]);
        define("USE_DITHERED_LOD_TRANSITION",
               Numbers[EnumHasAnyFlags(info.FeaturesFlags, MaterialFeatures::DitheredLODTransition) ? 1 : 0]);
        define("USE_GBUFFER_CUSTOM_DATA", Numbers[useCustomData ? 1 : 0]);
        define("USE_REFLECTIONS",
               Numbers[EnumHasAnyFlags(info.FeaturesFlags, MaterialFeatures::DisableReflections) ? 0 : 1]);
        define("MATERIAL_REFLECTIONS", Numbers[!EnumHasAnyFlags(info.FeaturesFlags, MaterialFeatures::DisableReflections) && EnumHasAnyFlags(info.FeaturesFlags, MaterialFeatures::ScreenSpaceReflections) ? 1 : 0]);
        define("USE_FOG", Numbers[EnumHasAnyFlags(info.FeaturesFlags, MaterialFeatures::DisableFog) ? 0 : 1]);
        define("USE_PIXEL_NORMAL_OFFSET_REFRACTION", Numbers[useForward && EnumHasAnyFlags(info.FeaturesFlags, MaterialFeatures::PixelNormalOffsetRefraction) ? 1 : 0]);
        define("LIGHTING_NO_DIRECTIONAL", Numbers[useForward && info.TransparentLightingMode == MaterialTransparentLightingMode::SurfaceNonDirectional ? 1 : 0]);

        // TODO: don't compile VS_Depth for deferred/forward materials if material doesn't use position offset or masking

        define("USE_TESSELLATION", Numbers[useTess ? 1 : 0]);
        define("TESSELLATION_IN_CONTROL_POINTS", "3");
        define("MATERIAL_TESSELLATION", Numbers[useTess ? static_cast<int32>(info.TessellationMode) : 0]);
        if (useTess)
        {
            define("MAX_TESSELLATION_FACTOR",
                   Numbers[Math::Min<int32>(info.MaxTessellationFactor, ARRAY_SIZE(Numbers) - 1)]);
        }
        else
        {
            define("MAX_TESSELLATION_FACTOR", "0");
        }

        // Helper macros (used by the parser)
        define("IS_SURFACE", Numbers[info.Domain == MaterialDomain::Surface ? 1 : 0]);
        define("IS_POST_FX", Numbers[info.Domain == MaterialDomain::PostProcess ? 1 : 0]);
        define("IS_GUI", Numbers[info.Domain == MaterialDomain::GUI ? 1 : 0]);
        define("IS_DECAL", Numbers[info.Domain == MaterialDomain::Decal ? 1 : 0]);
        define("IS_TERRAIN", Numbers[info.Domain == MaterialDomain::Terrain ? 1 : 0]);
        define("IS_PARTICLE", Numbers[info.Domain == MaterialDomain::Particle ? 1 : 0]);
        define("IS_DEFORMABLE", Numbers[info.Domain == MaterialDomain::Deformable ? 1 : 0]);
        define("USE_FORWARD", Numbers[useForward ? 1 : 0]);
        define("USE_DEFERRED",
               Numbers[isSurfaceOrTerrainOrDeformable && info.BlendMode == MaterialBlendMode::Opaque ? 1 : 0]);
        define("USE_DISTORTION", Numbers[useDistortion ? 1 : 0]);
    }

#endif

    bool Material::OnInit(AssetInitData& initData)
    {
        if (initData.SerializedVersion != ShaderStorage::Header::Version || initData.CustomData.Length() != sizeof(m_ShaderHeader))
        {
            LOG_WARNING("Resource", "Invalid material version or header.");
            return false;
        }

        Platform::MemoryCopy(&m_ShaderHeader, initData.CustomData.Get(), sizeof(m_ShaderHeader));
        return true;
    }

#if SE_EDITOR

    bool Material::Save()
    {
        Threading::ScopeLock lock(Locker);

        auto parent = GetShaderAsset();
        AssetInitData data;
        data.SerializedVersion = GetSerializedVersion();
        data.CustomData.Link(&m_ShaderHeader);

        MemoryWriteStream parameters(16);
        Params.Save(&parameters);
        SetChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS, ToSpan(parameters.GetHandle(), parameters.GetPosition()));

        if (!IsGraphShader())
        {
            Json::StringBuffer selections;
            CompactJsonWriter selectionsWriter(selections);
            JsonWriter& writer = selectionsWriter;
            writer.StartObject();
            writer.Key(SE_TEXT("groups"));
            writer.StartObject();
            for (const ShaderMacroGroup& group : m_VariantGroups)
            {
                writer.Key(group.Name);
                writer.StartArray();
                for (const String& member : group.Members)
                {
                    writer.String(member);
                }
                writer.EndArray(group.Members.Count());
            }
            writer.EndObject();
            writer.Key(SE_TEXT("selections"));
            writer.StartObject();
            for (int32 index = 0; index < m_Variants.Count(); index++)
            {
                const ShaderVariant& selection = m_Variants[index];
                writer.Key(selection.name);
                writer.String(selection.value);
            }
            writer.EndObject();
            writer.Key(SE_TEXT("parameterGroups"));
            writer.StartObject();
            for (const MaterialParameter& parameter : Params)
            {
                if (!parameter.m_Group.IsEmpty())
                {
                    writer.Key(parameter.GetShaderName());
                    writer.String(parameter.m_Group);
                }
            }
            writer.EndObject();
            writer.Key(SE_TEXT("parameterEnums"));
            writer.StartObject();
            for (const MaterialParameter& parameter : Params)
            {
                if (parameter.m_EnumValues.IsEmpty())
                {
                    continue;
                }
                writer.Key(parameter.GetShaderName());
                writer.StartObject();
                for (int32 index = 0; index < parameter.m_EnumValues.Count(); index++)
                {
                    writer.Key(parameter.m_EnumNames[index]);
                    writer.Int(parameter.m_EnumValues[index]);
                }
                writer.EndObject();
            }
            writer.EndObject();
            writer.EndObject();
            SetChunk(SHADER_FILE_CHUNK_MATERIAL_VARIANTS, ToSpan(reinterpret_cast<const byte*>(selections.GetString()), static_cast<int32>(selections.GetSize())));
        }

        return parent->SaveAsset(data);
    }

#endif
} // SE
