#include <Runtime/Resource/Importers/ImportMaterial.h>

#include <Runtime/Core/Encoding.h>
#include <Runtime/Core/Platform/File.h>
#include <Runtime/Core/Platform/FileSystem.h>
#include <Runtime/Core/Serialization/JsonWriters.hpp>
#include <Runtime/Core/TypeSystem/Types.h>
#include <Runtime/Resource/Assets/Materials/Material.h>
#include <Runtime/Resource/Assets/Materials/ShaderCacheManager.h>
#include <Runtime/Resource/Importers/AssetsImportingSystem.h>
#include <Runtime/Resource/Importers/CreateMaterial.h>
#include <Runtime/Resource/Storage/AssetStorages.h>

namespace SE
{
    CreateAssetResult ImportMaterial::Import(CreateAssetContext& context)
    {
        IMPORT_SETUP(Material, ShaderStorage::Header::Version);

        StringAnsi sourceCode;
        if (!File::ReadAllText(context.InputPath, sourceCode))
        {
            return CreateAssetResult::InvalidPath;
        }

        if (sourceCode.Length() < 10)
        {
            LOG_WARNING("Resource", "Empty material source file.");
            return CreateAssetResult::Error;
        }

        ShaderStorage::Header header;
        Platform::MemoryClear(&header, sizeof(header));
        header.Material.GraphVersion = -1;
        header.Material.Info         = MaterialOptions().Info;
        context.Data.CustomData.Copy(&header);

        if (!context.AllocateChunk(SHADER_FILE_CHUNK_SOURCE))
        {
            return CreateAssetResult::CannotAllocateChunk;
        }
        Json::StringBuffer sourceDescription;
        CompactJsonWriter  writer(sourceDescription);
        writer.StartObject();
        writer.JKEY("inlineCode");
        writer.Bool(false);
        writer.JKEY("source");
        writer.JsonWriter::String(AssetsImporting::GetImportPath(context.InputPath));
        writer.EndObject();

        // Compile the current file contents on load, using the Material asset's own cache.
        const auto& sourceChunk = context.Data.Header.Chunks[SHADER_FILE_CHUNK_SOURCE];
        sourceChunk->Data.Copy(reinterpret_cast<const byte*>(sourceDescription.GetString()), static_cast<int32>(sourceDescription.GetSize()));
        Encoding::EncryptBytes(sourceChunk->Get(), sourceChunk->Size());

        // Preserve saved parameter values on reimport. Loading synchronizes them with the new declarations.
        if (FileSystem::FileExists(context.TargetAssetPath))
        {
            const auto storage = AssetStorages::GetStorage(context.TargetAssetPath);
            if (!storage || storage->GetEntriesCount() != 1 || storage->GetEntry(0).Type != Typeof<Material>())
            {
                LOG_ERROR("Resource", "Cannot reimport material '{0}': invalid target asset.", context.TargetAssetPath);
                return CreateAssetResult::Error;
            }
            auto storageLock = storage->Lock();
            AssetInitData previous;
            if (!storage->LoadAssetHeader(0, previous))
            {
                return CreateAssetResult::Error;
            }
            StorageChunk* parameters = previous.Header.Chunks[SHADER_FILE_CHUNK_MATERIAL_PARAMS];
            if (parameters)
            {
                if (!storage->LoadAssetChunk(parameters))
                {
                    return CreateAssetResult::Error;
                }
                if (!context.AllocateChunk(SHADER_FILE_CHUNK_MATERIAL_PARAMS))
                {
                    return CreateAssetResult::CannotAllocateChunk;
                }
                context.Data.Header.Chunks[SHADER_FILE_CHUNK_MATERIAL_PARAMS]->Data.Copy(parameters->Data);
            }
        }

#if SE_EDITOR || COMPILE_WITH_SHADER_CACHE_MANAGER
        ShaderCacheManager::RemoveCache(context.Data.Header.ID);
#endif
        return CreateAssetResult::Ok;
    }
} // namespace SE
