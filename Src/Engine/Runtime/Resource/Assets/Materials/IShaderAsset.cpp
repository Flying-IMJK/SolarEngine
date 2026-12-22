#include <Runtime/Resource/Assets/Materials/IShaderAsset.h>

#include <Runtime/Core/Encoding.h>
#include <Runtime/Core/Platform/File.h>
#include <Runtime/Core/Platform/FileSystem.h>
#include <Runtime/Core/Serialization/MemoryReadStream.h>
#include <Runtime/Core/Serialization/MemoryWriteStream.h>
#include <Runtime/Core/Types/DateTime.h>

#include "Runtime/Resource/Importers/AssetsImportingSystem.h"
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/GlobalSettings_GPU.h>
#include <Runtime/Resource/Assets/Materials/ShaderCacheManager.h>
#include <Runtime/Resource/Storage/StorageChunk.h>
#include <Runtime/ShaderCompilation/ShadersCompilation.h>
#include <Runtime/ShaderCompilation/Slang/Artifact/ShaderArtifactReader.h>
#if SE_EDITOR
#include <Runtime/Core/Serialization/Json.h>
#include <Runtime/EngineContext.h>
#endif

namespace SE
{
    ShaderStorage::CachingMode ShaderStorage::CurrentCachingMode =
#if SE_EDITOR
        CachingMode::ProjectCache;
#else
        CachingMode::AssetInternal;
#endif
    const int32 ShaderStorage::MagicCode = -842185133;

    ShaderStorage::CachingMode ShaderStorage::GetCachingMode()
    {
/*#if !COMPILE_WITH_SHADER_CACHE_MANAGER
        if (CurrentCachingMode == CachingMode::ProjectCache)
            return CachingMode::AssetInternal;
#endif*/
        return CurrentCachingMode;
    }


    bool IShaderAsset::IsNullRenderer()
    {
        return false;// GPUDevice::instance->GetRendererType() == RendererType::Null;
    }

    int32 IShaderAsset::GetCacheChunkIndex()
    {
        return GetCacheChunkIndex(GPUDevice::instance->GetShaderProfile());
    }

    int32 IShaderAsset::GetCacheChunkIndex(ShaderProfile profile)
    {
        int32 result;
        switch (profile)
        {
        case ShaderProfile::DirectX_SM6:
            result = SHADER_FILE_CHUNK_INTERNAL_D3D_SM6_CACHE;
            break;
        case ShaderProfile::DirectX_SM5:
            result = SHADER_FILE_CHUNK_INTERNAL_D3D_SM5_CACHE;
            break;
        case ShaderProfile::DirectX_SM4:
            result = SHADER_FILE_CHUNK_INTERNAL_D3D_SM4_CACHE;
            break;
        case ShaderProfile::GLSL_410:
            result = SHADER_FILE_CHUNK_INTERNAL_GLSL_410_CACHE;
            break;
        case ShaderProfile::GLSL_440:
            result = SHADER_FILE_CHUNK_INTERNAL_GLSL_440_CACHE;
            break;
        case ShaderProfile::Vulkan_SM5:
            result = SHADER_FILE_CHUNK_INTERNAL_VULKAN_SM5_CACHE;
            break;
        default:
            result = SHADER_FILE_CHUNK_INTERNAL_GENERIC_CACHE;
            break;
        }
        return result;
    }

#if SE_EDITOR
    namespace
    {
        uint32 Fingerprint(const BytesContainer& data)
        {
            uint32 hash = 2166136261u;
            for (int32 i = 0; i < data.Length(); ++i)
                hash = (hash ^ data.Get()[i]) * 16777619u;
            return hash;
        }

        // The payload stays a raw ShaderArtifact artifact. Dependency metadata is a separate record, tied to the exact
        // profile and payload fingerprint so an interrupted cache write cannot publish a mismatched pair.
        bool ReadDependencies(const BytesContainer& metadata, const BytesContainer& shader, ShaderProfile profile, List<String>& includes)
        {
            if (metadata.Length() < 4 * sizeof(uint32))
                return false;
            MemoryReadStream stream(metadata.Get(), metadata.Length());
            uint32           version, storedProfile, hash, count;
            stream.Read(version);
            stream.Read(storedProfile);
            stream.Read(hash);
            stream.Read(count);
            if (version != 2 || storedProfile != static_cast<uint32>(profile) || hash != Fingerprint(shader) || count > (stream.GetLength() - stream.GetPosition()) / (sizeof(uint32) + sizeof(DateTime)))
                return false;
            includes.Clear();
            for (uint32 i = 0; i < count; ++i)
            {
                if (stream.GetLength() - stream.GetPosition() < sizeof(uint32))
                    return false;
                uint32 length;
                stream.Read(length);
                if (length > (stream.GetLength() - stream.GetPosition()) / sizeof(Char) || stream.GetLength() - stream.GetPosition() - length * sizeof(Char) < sizeof(DateTime))
                    return false;
                String path(reinterpret_cast<const Char*>(stream.GetPositionHandle()), length);
                stream.SetPosition(stream.GetPosition() + length * sizeof(Char));
                DateTime timestamp;
                stream.Read(timestamp);
                path = AssetsImporting::RestoreImportPath(path);
                if (!FileSystem::FileExists(path) || FileSystem::GetFileLastEditTime(path) != timestamp)
                    return false;
                includes.Add(path);
            }
            return stream.GetPosition() == stream.GetLength();
        }

        void WriteDependencies(MemoryWriteStream& writer, const BytesContainer& shader, ShaderProfile profile, const List<String>& includes)
        {
            writer.Write(static_cast<uint32>(2));
            writer.Write(static_cast<uint32>(profile));
            writer.Write(Fingerprint(shader));
            writer.Write(static_cast<uint32>(includes.Count()));
            for (const String& path : includes)
            {
                const String importPath = AssetsImporting::GetImportPath(path);
                writer.Write(static_cast<uint32>(importPath.Length()));
                writer.WriteBytes(reinterpret_cast<const byte*>(importPath.Get()), importPath.Length() * sizeof(Char));
                writer.Write(FileSystem::GetFileLastEditTime(path));
            }
        }
    } // namespace

    void IShaderAsset::InitCompilationRequest(ShaderCompileRequest& request, StringAnsi& preamble)
    {
#if PLATFORM_WINDOWS
        preamble += "#define PLATFORM_WINDOWS 1\n";
#elif PLATFORM_LINUX
        preamble += "#define PLATFORM_LINUX 1\n";
#elif PLATFORM_MAC
        preamble += "#define PLATFORM_MAC 1\n";
#endif
        preamble += "#define SE_EDITOR 1\n";
    }
#endif

    bool IShaderAsset::LoadShaderCache(ShaderCacheResult& result)
    {
        result.Data.Release();
        result.Includes.Clear();
        result.Parameters.Clear();
        result.reCompilation = false;
        result.Profile       = ShaderProfile::Unknown;
        BinaryAsset* parent  = GetShaderAsset();
        if (!parent || !GPUDevice::instance)
        {
            return false;
        }
        result.Profile = GPUDevice::instance->GetShaderProfile();

#if SE_EDITOR
        // Resolve the entry before checking caches so cache hits also retain source notifications.
        if (!parent->HasChunk(SHADER_FILE_CHUNK_SOURCE) || !parent->LoadChunks(GET_CHUNK_FLAG(SHADER_FILE_CHUNK_SOURCE)))
        {
            LOG_ERROR("Resource", "Missing shader source description for '{0}'.", parent->ToString());
            return false;
        }
        const StorageChunk* sourceChunk = parent->GetChunk(SHADER_FILE_CHUNK_SOURCE);
        if (!sourceChunk || sourceChunk->Size() == 0)
        {
            LOG_ERROR("Resource", "Empty shader source description for '{0}'.", parent->ToString());
            return false;
        }

        BytesContainer decrypted;
        decrypted.Copy(sourceChunk->Data);
        Encoding::DecryptBytes(decrypted.Get(), decrypted.Length());
        Json::Document sourceDescription;
        sourceDescription.Parse(reinterpret_cast<const char*>(decrypted.Get()), decrypted.Length());
        if (sourceDescription.HasParseError())
        {
            LOG_ERROR("Resource", "Invalid shader source JSON for '{0}' at byte {1}.", parent->ToString(), sourceDescription.GetErrorOffset());
            return false;
        }

        const bool  inlineCode  = sourceDescription["inlineCode"].GetBool();
        const auto& sourceValue = sourceDescription["source"];

        String sourcePath;

        if (!inlineCode)
        {
            sourcePath = String(sourceValue.GetString(), sourceValue.GetStringLength());

            if (sourcePath.IsEmpty())
            {
                LOG_ERROR("Resource", "Empty shader source path for '{0}'.", parent->ToString());
                return false;
            }

            sourcePath = AssetsImporting::RestoreImportPath(sourcePath);

            result.Includes.Add(sourcePath);
            RegisterForShaderReloads(parent, result);
        }
#endif

        const ShaderProfile                   profile    = result.Profile;
        const int32                           chunkIndex = GetCacheChunkIndex(profile);
        const auto                            mode       = ShaderStorage::GetCachingMode();
        ShaderCacheManager::CachedEntryHandle entry;
        BytesContainer                        cache;
        BytesContainer                        dependencies;
        bool                                  hasCache = false;
        if (mode == ShaderStorage::CachingMode::AssetInternal && parent->HasChunk(chunkIndex))
        {
            if (!parent->HasChunkLoaded(chunkIndex) && !parent->LoadChunks(GET_CHUNK_FLAG(chunkIndex)))
            {
                return false;
            }
            const StorageChunk* chunk = parent->GetChunk(chunkIndex);
            if (chunk && chunk->IsValid())
            {
                cache.Copy(chunk->Data);
                hasCache = true;
            }
#if SE_EDITOR
            if (parent->HasChunk(SHADER_FILE_CHUNK_DEPENDENCIES) &&
                parent->LoadChunks(GET_CHUNK_FLAG(SHADER_FILE_CHUNK_DEPENDENCIES)))
            {
                const StorageChunk* metadata = parent->GetChunk(SHADER_FILE_CHUNK_DEPENDENCIES);
                if (metadata && metadata->IsValid())
                {
                    dependencies.Copy(metadata->Data);
                }
            }
#endif
        }
        else if (mode == ShaderStorage::CachingMode::ProjectCache)
        {
            const bool     exists = ShaderCacheManager::TryGetEntry(profile, parent->GetID(), entry);

            DateTime assetTime;
            if (parent->storage)
            {
                assetTime = FileSystem::GetFileLastEditTime(parent->storage->GetPath());
            }
            else
            {
                assetTime = DateTime::MinValue();
            }

            hasCache = exists && entry.GetModificationDate() >= assetTime && ShaderCacheManager::GetCache(profile, entry, cache);

#if SE_EDITOR
            if (hasCache)
            {
                File::ReadAllBytes(entry.Path + SE_TEXT(".deps"), dependencies);
            }
#endif
        }

        String error;
        bool   valid = hasCache && ShaderArtifactReader::ReadAndValidate(cache.Get(), cache.Length(), error);
#if SE_EDITOR
        List<String> cachedIncludes;
        valid = valid && !GPU_FORCE_RECOMPILE_SHADERS && ReadDependencies(dependencies, cache, profile, cachedIncludes);
        if (valid && !inlineCode)
        {
            valid = false;
            for (const String& path : cachedIncludes)
            {
                if (FileSystem::AreFilePathsEqual(path, sourcePath))
                {
                    valid = true;
                    break;
                }
            }
        }
#endif
        if (valid)
        {
#if SE_EDITOR
            result.Includes = MoveTemp(cachedIncludes);
#endif
            result.Data.Copy(cache);
            result.reCompilation = false;
            return true;
        }

#if SE_EDITOR
        ShaderCompileRequest request;

        if (inlineCode)
        {
            request.SourcePath = parent->GetPath();
        }
        else
        {
            request.SourcePath = sourcePath;
        }


        request.ShaderName = FileSystem::GetFileNameWithoutExtension(request.SourcePath);
        request.Targets.Add(profile);

        StringAnsi sourceCode;
        if (inlineCode)
        {
            sourceCode = StringAnsi(sourceValue.GetString(), sourceValue.GetStringLength());
        }
        else if (!File::ReadAllText(sourcePath, sourceCode))
        {
            LOG_ERROR("Resource", "Cannot read shader source '{0}' for '{1}'.", sourcePath, parent->ToString());
            return false;
        }

        StringAnsi source;
        InitCompilationRequest(request, source);
        source += sourceCode;

        request.SourceCode       = source.Get();
        request.SourceCodeLength = source.Length();

        ShaderCompileResult compiled = ShadersCompilation::CompileSlang(request);
        for (const String& path : compiled.SourceDependencies)
        {
            if (!FileSystem::AreFilePathsEqual(path, parent->GetPath()) && !result.Includes.Contains(path))
            {
                result.Includes.Add(path);
            }
        }

        if (!compiled.Success)
        {
            LOG_ERROR("Resource", "Cannot compile ShaderArtifact shader '{0}': {1}", parent->ToString(), compiled.CompileMessage);
            return false;
        }

        result.Data.Copy(compiled.ShaderData);
        result.Parameters = MoveTemp(compiled.Parameters);
        result.MaterialInfo = compiled.MaterialInfo;
        result.reCompilation = true;
        return true;
#else
        LOG_ERROR("Resource", "Missing or invalid precompiled ShaderArtifact shader '{0}': {1}", parent->ToString(), error);
        return false;
#endif
    }

#if SE_EDITOR
    bool IShaderAsset::SaveShaderCache(const ShaderCacheResult& result)
    {
        BinaryAsset* parent = GetShaderAsset();
        if (!parent)
            return false;
        const ShaderProfile profile    = result.Profile;
        const int32         chunkIndex = GetCacheChunkIndex(profile);
        const auto          mode       = ShaderStorage::GetCachingMode();
        MemoryWriteStream   metadata;
        WriteDependencies(metadata, result.Data, profile, result.Includes);

        if (mode == ShaderStorage::CachingMode::AssetInternal)
        {
            StorageChunk* target          = parent->GetOrCreateChunk(chunkIndex);
            StorageChunk* dependencyChunk = parent->GetOrCreateChunk(SHADER_FILE_CHUNK_DEPENDENCIES);
            if (!target || !dependencyChunk)
            {
                return false;
            }
            target->Data.Copy(result.Data);
            dependencyChunk->Data.Copy(metadata.GetHandle(), metadata.GetLength());
            if (!Save())
            {
                return false;
            }
        }
        else if (mode == ShaderStorage::CachingMode::ProjectCache)
        {
            ShaderCacheManager::CachedEntryHandle entry;
            ShaderCacheManager::TryGetEntry(profile, parent->GetID(), entry);
            MemoryWriteStream writer;
            writer.WriteBytes(result.Data.Get(), result.Data.Length());
            if (!ShaderCacheManager::SetCache(profile, entry, writer) ||
                !metadata.SaveToFile(entry.Path + SE_TEXT(".deps")))
            {
                LOG_WARNING("Resource", "Cannot save ShaderArtifact shader cache '{0}'.", parent->ToString());
            }
        }

        return true;
    }
#endif

    void IShaderAsset::RegisterForShaderReloads(Asset* pAsset, const ShaderCacheResult& cache)
    {
        for (const String& path : cache.Includes)
        {
            ShadersCompilation::RegisterForShaderReloads(pAsset, path);
        }
    }

    void IShaderAsset::UnregisterForShaderReloads(Asset* pAsset)
    {
        ShadersCompilation::UnregisterForShaderReloads(pAsset);
    }
} // namespace SE
