#pragma once

#include "Runtime/Core/Types/Strings/String.h"
#include "Runtime/Core/Types/UID.h"
#include "Runtime/API.h"

#include "Types.h"

namespace SE
{
    struct TextureUtilsOptions;
    struct ModelUtilsOptions;
    struct MaterialOptions;

    SE_CLASS(API(Static))
    class SE_API_RUNTIME AssetsImporting
    {
        SCRIPTING_TYPE_MIN(AssetsImporting)
    public:

        /// <summary>
        /// If true store asset import path relative to the current workspace, otherwise will store absolute path.
        /// </summary>
        static bool UseImportPathRelative;

        /// <summary>
        /// The create texture tag (using internal import pipeline to crate texture asset from custom image source).
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateTextureTag;

        /// <summary>
        /// The create texture from raw data. Argument must be TextureData*.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateTextureAsTextureDataTag;

        /// <summary>
        /// The create texture from raw data. Argument must be TextureInitData*.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateTextureAsInitDataTag;

        /// <summary>
        /// The create material tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateMaterialTag;

        /// <summary>
        /// The create material instance tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateMaterialInstanceTag;

        /// <summary>
        /// The create shader tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateShaderTag;

        /// <summary>
        /// The create cube texture tag. Argument must be TextureData*.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateCubeTextureTag;

        /// <summary>
        /// The create model tag. Argument must be ModelData*.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateModelTag;

        /// <summary>
        /// The create raw data asset tag. Argument must be BytesContainer*.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateRawDataTag;

        /// <summary>
        /// The create collision data asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateCollisionDataTag;

        /// <summary>
        /// The create animation graph asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateAnimationGraphTag;

        /// <summary>
        /// The create skeleton mask asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateSkeletonMaskTag;

        /// <summary>
        /// The create particle emitter asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateParticleEmitterTag;

        /// <summary>
        /// The create particle system asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateParticleSystemTag;

        /// <summary>
        /// The create scene animation asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateSceneAnimationTag;

        /// <summary>
        /// The create material function asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateMaterialFunctionTag;

        /// <summary>
        /// The create particle graph function asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateParticleEmitterFunctionTag;

        /// <summary>
        /// The create animation graph function asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateAnimationGraphFunctionTag;

        /// <summary>
        /// The create animation asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateAnimationTag;

        /// <summary>
        /// The create Behavior Tree asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateBehaviorTreeTag;

        /// <summary>
        /// The create visual script asset tag.
        /// </summary>
        SE_FIELD(API(ReadOnly))
        static const String CreateVisualScriptTag;

    public:

        /// <summary>
        /// Gets the asset importer by file extension.
        /// </summary>
        /// <param name="extension">The file extension.</param>
        /// <returns>Importer or null if not found.</returns>
        static const AssetImporter* GetImporter(const String& extension);

        /// <summary>
        /// Gets the asset creator by tag.
        /// </summary>
        /// <param name="tag">The tag.</param>
        /// <returns>Creator or null if not found.</returns>
        static const AssetCreator* GetCreator(const String& tag);

    public:
        /// <summary>
        /// Creates new asset.
        /// </summary>
        /// <param name="importFunc">The import function.</param>
        /// <param name="outputPath">The output path.</param>
        /// <param name="assetId">The asset identifier. If valid then used as new asset id. Set to the actual asset id after import.</param>
        /// <param name="arg">The custom argument.</param>
        /// <returns>False if fails, otherwise false.</returns>
        static bool Create(const CreateAssetFunction& importFunc, const StringView& outputPath, UID& assetId, void* arg = nullptr);

        /// <summary>
        /// Creates new asset.
        /// </summary>
        /// <param name="importFunc">The import function.</param>
        /// <param name="outputPath">The output path.</param>
        /// <param name="arg">The custom argument.</param>
        /// <returns>False if fails, otherwise false.</returns>
        static bool Create(const CreateAssetFunction& importFunc, const StringView& outputPath, void* arg = nullptr)
        {
            UID id = UID::Empty;
            return Create(importFunc, outputPath, id, arg);
        }

        /// <summary>
        /// Creates new asset.
        /// </summary>
        /// <param name="tag">The asset type tag.</param>
        /// <param name="outputPath">The output path.</param>
        /// <param name="assetId">The asset identifier.</param>
        /// <param name="arg">The custom argument.</param>
        /// <returns>False if fails, otherwise false.</returns>
        static bool Create(const String& tag, const StringView& outputPath, UID& assetId, void* arg = nullptr);

        /// <summary>
        /// Creates new asset.
        /// </summary>
        /// <param name="tag">The asset type tag.</param>
        /// <param name="outputPath">The output path.</param>
        /// <param name="arg">The custom argument.</param>
        /// <returns>false if fails, otherwise false.</returns>
        static bool Create(const String& tag, const StringView& outputPath, void* arg = nullptr)
        {
            UID id = UID::Empty;
            return Create(tag, outputPath, id, arg);
        }

        /// <summary>
        /// Creates a material through the registered creator using native creation options.
        /// </summary>
        /// <param name="tag">The material creation tag.</param>
        /// <param name="outputPath">The result asset file path.</param>
        /// <param name="options">The creation settings, consumed during this call.</param>
        /// <returns>True on success, or false if the tag is incompatible or creation fails.</returns>
        SE_FUNCTION(API())
        static bool Create(const String& tag, const String& outputPath, const MaterialOptions& options);

        /// Creates a persistent instance of a Material. Arguments are consumed during this call.
        /// Returns true on success; a failed parent load does not create an asset.
        SE_FUNCTION(API())
        static bool CreateMaterialInstance(const String& outputPath, const UID& parentMaterialID);

        /// <summary>
        /// Imports file and creates asset. If asset already exists overwrites it's contents.
        /// </summary>
        /// <param name="inputPath">The input path.</param>
        /// <param name="outputPath">The output path.</param>
        /// <param name="assetId">The asset identifier. If valid then used as new asset id. Set to the actual asset id after import.</param>
        /// <param name="arg">The custom argument.</param>
        /// <returns>False if fails, otherwise True.</returns>
        SE_FUNCTION(API())
        static bool Import(const StringView& inputPath, const StringView& outputPath, UID& assetId, void* arg);

        /// <summary>
        /// Imports file and creates asset. If asset already exists overwrites it's contents.
        /// </summary>
        /// <param name="inputPath">The input path.</param>
        /// <param name="outputPath">The output path.</param>
        /// <param name="arg">The custom argument.</param>
        /// <returns>False if fails, otherwise True.</returns>
        SE_FUNCTION(API())
        static bool Import(const StringView& inputPath, const StringView& outputPath, void* arg)
        {
            UID id = UID::Empty;
            return Import(inputPath, outputPath, id, arg);
        }

        /// <summary>
        /// Imports file and creates asset only if source file has been modified. If asset already exists overwrites it's contents.
        /// </summary>
        /// <param name="inputPath">The input path.</param>
        /// <param name="outputPath">The output path.</param>
        /// <param name="assetId">The asset identifier. If valid then used as new asset id. Set to the actual asset id after import.</param>
        /// <param name="arg">The custom argument.</param>
        /// <returns>False if fails, otherwise True.</returns>
        static bool ImportIfEdited(const StringView& inputPath, const StringView& outputPath, UID& assetId, void* arg = nullptr);

        /// <summary>
        /// Imports file and creates asset only if source file has been modified. If asset already exists overwrites it's contents.
        /// </summary>
        /// <param name="inputPath">The input path.</param>
        /// <param name="outputPath">The output path.</param>
        /// <param name="arg">The custom argument.</param>
        /// <returns>False if fails, otherwise True.</returns>
        static bool ImportIfEdited(const StringView& inputPath, const StringView& outputPath, void* arg = nullptr)
        {
            UID id = UID::Empty;
            return ImportIfEdited(inputPath, outputPath, id, arg);
        }

        // Converts source files path into the relative format if enabled by the project settings. Result path can be stored in asset for reimports.
        static String GetImportPath(const String& path);

        // Restores stored import paths to normalized absolute paths. Empty paths stay empty; the relative-path setting is ignored.
        static String RestoreImportPath(const String& path);

        SE_FUNCTION(API())
        static bool TryRestoreImportOptions(TextureUtilsOptions& options, String assetPath);

        SE_FUNCTION(API())
        static bool TryRestoreImportOptions(ModelUtilsOptions& options, String assetPath);

        SE_FUNCTION(API())
        static String CanImport(const StringView& extension);

        /// <summary>
        /// Imports the texture asset file to the target location.
        /// </summary>
        /// <param name="inputPath">The source file path.</param>
        /// <param name="outputPath">The result asset file path.</param>
        /// <param name="options">The import settings.</param>
        /// <returns>False if importing failed, otherwise false.</returns>
        SE_FUNCTION(API())
        static bool Import(const String& inputPath, const String& outputPath, const TextureUtilsOptions& options);

        /// <summary>
        /// Imports the model asset file to the target location.
        /// </summary>
        /// <param name="inputPath">The source file path.</param>
        /// <param name="outputPath">The result asset file path.</param>
        /// <param name="options">The import settings.</param>
        /// <returns>False if importing failed, otherwise false.</returns>
        SE_FUNCTION(API())
        static bool Import(const String& inputPath, const String& outputPath, const ModelUtilsOptions& options);

    private:
        static bool Create(const CreateAssetFunction& callback, const StringView& inputPath, const StringView& outputPath, UID& assetId, void* arg);
    };
} // SE
