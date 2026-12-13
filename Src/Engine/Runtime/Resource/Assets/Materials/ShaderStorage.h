#pragma once
#include <Runtime/Core/Types/UID.h>
#include <Runtime/Render/Assets/Material/MaterialInfo.h>

namespace SE
{
    // Shader file data mapping to asset chunks (allows to support shader precompiled for multiple rendering backends)
    #define SHADER_FILE_CHUNK_MATERIAL_PARAMS 0
    #define SHADER_FILE_CHUNK_INTERNAL_D3D_SM5_CACHE 1
    #define SHADER_FILE_CHUNK_INTERNAL_D3D_SM4_CACHE 2
    #define SHADER_FILE_CHUNK_INTERNAL_GLSL_410_CACHE 3
    #define SHADER_FILE_CHUNK_INTERNAL_GLSL_440_CACHE 4
    #define SHADER_FILE_CHUNK_INTERNAL_VULKAN_SM5_CACHE 5
    #define SHADER_FILE_CHUNK_INTERNAL_GENERIC_CACHE 6
    #define SHADER_FILE_CHUNK_INTERNAL_D3D_SM6_CACHE 7
    #define SHADER_FILE_CHUNK_MATERIAL_VARIANTS 8
#define SHADER_FILE_CHUNK_DEPENDENCIES 9
#define SHADER_FILE_CHUNK_VISJECT_SURFACE 14
#define SHADER_FILE_CHUNK_SOURCE 15

    /// <summary>
    /// Contains shader data that is used during creating shaders/materials
    /// </summary>
    class ShaderStorage
    {
    public:
        /// <summary>
        /// Different shader cache storage modes (disabled, inside asset and in project cache)
        /// </summary>
        enum class CachingMode
        {
            Disabled = 0,
            AssetInternal,
            ProjectCache
        };

        /// <summary>
        /// Current shaders caching mode to use
        /// </summary>
        static CachingMode CurrentCachingMode;

        /// <summary>
        /// Gets caching mode to use for shaders
        /// </summary>
        /// <returns>Caching mode</returns>
        static CachingMode GetCachingMode();

    public:
        /// <summary>
        /// Packed version of the Magic Code for shader files
        /// </summary>
        static const int32 MagicCode;

    public:
        /// <summary>
        /// Shared shader and material asset header, version 2
        /// </summary>
        struct Header
        {
            static const int32 Version = 2;

            union
            {
                struct
                {

                } Shader;

                struct
                {
                    /// <summary>
                    /// The material graph version.
                    /// </summary>
                    int32 GraphVersion;

                    /// <summary>
                    /// The material additional information.
                    /// </summary>
                    MaterialInfo Info;

                    /// Unused bytes preserve the shared header layout for Shader and graph assets.
                    /// File materials resolve their source through SHADER_FILE_CHUNK_SOURCE.
                    byte Reserved[sizeof(UID)];
                } Material;

                struct
                {
                    /// <summary>
                    /// The particle emitter graph version.
                    /// </summary>
                    int32 GraphVersion;

                    /// <summary>
                    /// The custom particles data size (in bytes).
                    /// </summary>
                    int32 CustomDataSize;
                } ParticleEmitter;
            };

            Header()
            {
            }
        };
    };
}
