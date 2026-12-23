#pragma once

#include <Runtime/Core/Scripting/ScriptingType.h>
#include <Runtime/Core/Types/Collections/DataContainer.h>
#include <Runtime/Core/Types/Collections/List.h>
#include <Runtime/Core/Types/Strings/String.h>
#include <Runtime/Core/Types/Strings/StringID.h>
#include <Runtime/API.h>
#include <Runtime/Graphics/Base/GPUEnums.h>
#include <Runtime/Render/Assets/Material/MaterialInfo.h>
#include <Runtime/ShaderCompilation/Slang/ShaderVariantPlanner.h>

namespace SE
{
    // Logical types exported from Shader source, independent of material storage and GPU layout.
    enum class ShaderParameterType : byte
    {
        Invalid,
        Bool,
        Integer,
        Float,
        Vector2,
        Vector3,
        Vector4,
        Color,
        Matrix,
        Texture,
        CubeTexture,
        Enum,
    };

    // Only leaf parameters are exported. ShaderName retains the full path through nested structs.
    struct SE_API_RUNTIME MaterialParameterDeclaration
    {
        String              Name;
        String              Group;
        StringID            ShaderName;
        ShaderParameterType Type = ShaderParameterType::Invalid;
        String              TypeName;
        bool                IsReadOnly = false;
        List<String>        EnumNames;
        List<int32>         EnumValues;
        BytesContainer      DefaultValue;

        uint32 GetValueSize() const;
    };

    SE_STRUCT(API())
    struct SE_API_RUNTIME ShaderVariant
	{
        SCRIPTING_TYPE_MIN(ShaderVariant)
        SE_FIELD(API())
        String name;
        SE_FIELD(API())
	    String value;

	    ShaderVariant() = default;
        ShaderVariant(const String& name, const String& value) : name(name), value(value) {}
	    ShaderVariant(String&& name, String&& value) : name(MoveTemp(name)), value(MoveTemp(value)) {}
	};

    SE_STRUCT(API())
    struct SE_API_RUNTIME ShaderVariants
    {
        SCRIPTING_TYPE_MIN(ShaderVariants)
    private:
        List<ShaderVariant> m_VariantList;
    public:
        void Add(const ShaderVariant& variant);

        void Add(String& name, String& value);

        void Push(const ShaderVariant& variant);

        void Push(const ShaderVariants& variants);

        void Push(const String& name, const String& value);

        void Pop();

        void Pop(int count);

        int Count() const;

        void Clear();

        ShaderVariant& At(int32 index)
        {
            return m_VariantList.Get()[index];
        }

        const ShaderVariant& At(int32 index) const
        {
            return m_VariantList.Get()[index];
        }

        ShaderVariant& operator[](int32 index)
        {
            return m_VariantList.Get()[index];
        }

        const ShaderVariant& operator[](int32 index) const
        {
            return m_VariantList.Get()[index];
        }

        StringID ToStringID();
    };

	struct SE_API_RUNTIME ShaderCompileRequest
	{
		String ShaderName;
		String SourcePath;
		char* SourceCode;
        int SourceCodeLength;
        bool                 CompileMaterialParameter = false;
        List<ShaderProfile> Targets;
        List<ShaderVariants> VariantSelections;
	};

    
    struct SE_API_RUNTIME ShaderCompileMaterial
    {
        MaterialDomain Domain;
        MaterialBlendMode BlendMode;
        MaterialShadingModel ShadingModel;
        CullMode CullMode;
        
        List<ShaderMacroGroup> MaterialVariantGroups;
    };
    
    struct SE_API_RUNTIME ShaderCompileResult
    {
        bool            Success = false;
        String          CompileMessage = SE_TEXT("");
        List<String>    SourceDependencies = {};
        List<byte>                         ShaderData         = {};
        List<MaterialParameterDeclaration> Parameters = {};
        
        ShaderCompileMaterial MaterialInfo;
    };
}
