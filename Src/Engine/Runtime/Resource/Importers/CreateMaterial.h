#pragma once

#include <Runtime/Core/Math/Color.h>
#include <Runtime/Core/Types/UID.h>
#include <Runtime/Core/TypeSystem/IType.h>
#include <Runtime/Resource/Assets/Materials/Material.h>
#include <Runtime/Resource/Importers/Types.h>

namespace SE
{
    SE_STRUCT(API())
    struct SE_API_RUNTIME MaterialOptions
	{
        SCRIPTING_TYPE_MIN(MaterialOptions)

        /// <summary>The Shader reference. Other creation settings retain their native defaults when marshalled.</summary>
        SE_FIELD(API())
        UID ShaderID = UID::Empty;
		SE_FIELD(API())
        MaterialInfo Info;

		SE_STRUCT(API())
		struct MaterialDiffuse
		{
			SCRIPTING_TYPE_MIN(MaterialDiffuse)

			SE_FIELD(API())
			Color Color = Colors::White;
            SE_FIELD(API())
			UID Texture = UID::Empty;
			SE_FIELD(API())
			bool HasAlphaMask = false;
		};
        SE_FIELD(API()) 
        MaterialDiffuse Diffuse;

		SE_STRUCT(API())
		struct MaterialEmissive
		{
			SCRIPTING_TYPE_MIN(MaterialEmissive)
            SE_FIELD(API())
			Color Color = Colors::Transparent;
			SE_FIELD(API())
			UID Texture = UID::Empty;
		};
        SE_FIELD(API()) 
        MaterialEmissive Emissive;

        SE_STRUCT(API())
		struct MaterialOpacity
		{
			SCRIPTING_TYPE_MIN(MaterialOpacity)

			SE_FIELD(API())
			float Value = 1.0f;
			SE_FIELD(API())
			UID Texture = UID::Empty;
		};
        SE_FIELD(API()) 
        MaterialOpacity Opacity;

        SE_STRUCT(API())
		struct MaterialRoughness
		{
            SCRIPTING_TYPE_MIN(MaterialRoughness)

			SE_FIELD(API())
			float Value = 0.5f;
			SE_FIELD(API())
			UID Texture = UID::Empty;
		};
        SE_FIELD(API()) 
        MaterialRoughness Roughness;

        SE_STRUCT(API())
		struct MaterialNormals
		{
            SCRIPTING_TYPE_MIN(MaterialNormals)

			SE_FIELD(API())
			UID Texture = UID::Empty;
		};
        SE_FIELD(API()) 
        MaterialNormals Normals;

        /// <summary>
        /// Selects the immutable asset source and initializes authoring defaults.
        /// </summary>
        explicit MaterialOptions();
    };

	/// <summary>
	/// Creating materials utility
	/// </summary>
	class CreateMaterial
	{
	public:
		/// <summary>
		/// Creates the material asset.
		/// </summary>
		/// <param name="context">The importing context.</param>
		/// <returns>Result.</returns>
		static CreateAssetResult Create(CreateAssetContext& context);
	};

} // SE

