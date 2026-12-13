#include "SlangShaderCompiler.h"

#include <Runtime/EngineContext.h>
#include <Runtime/Core/Platform/FileSystem.h>
#include <Runtime/Core/Platform/StringUtils.h>
#include <Runtime/Core/Types/Collections/List.h>
#include <Runtime/Core/Types/Collections/Sorting.h>
#include <Runtime/ShaderCompilation/Slang/Artifact/ShaderArtifact.h>
#include <Runtime/ShaderCompilation/Slang/Artifact/ShaderArtifactReader.h>
#include <Runtime/ShaderCompilation/Slang/Artifact/ShaderArtifactUtil.h>
#include <Runtime/ShaderCompilation/Slang/Artifact/ShaderArtifactWriter.h>
#include <Runtime/ShaderCompilation/Slang/SlangShaderFileSystem.h>
#include <Runtime/ShaderCompilation/Slang/SlangVertexInputCompiler.h>

#include <slang-com-ptr.h>
#include <slang-tag-version.h>
#include <slang.h>

namespace SE
{
	namespace
	{
	    enum class ShaderParamFlags : uint32
        {
            ShaderColorParam = 1 << 0,
            ShaderParam = 1 << 1,

            ShaderReadOnly = 1 << 2,
            MAX = 1 << 3,
            None = 1 << 31,
        };

        SE_ENUM_OPERATORS(ShaderParamFlags);

        const char* GetShaderParamAttributeChar(ShaderParamFlags flag)
        {
            switch (flag) {
                case ShaderParamFlags::ShaderColorParam:
                    return "ShaderColorParam";
                    break;
                case ShaderParamFlags::ShaderParam:
                    return "ShaderParam";
                    break;
                case ShaderParamFlags::ShaderReadOnly:
                    return "ShaderReadOnly";
                    break;
                default: return "";
            }
        }

        ShaderParamFlags GetVariableFlags(slang::VariableReflection* variable)
        {
            ShaderParamFlags currentFlags = ShaderParamFlags::None;
            for (uint32 attributeIndex = 0; variable && attributeIndex < variable->getUserAttributeCount(); attributeIndex++)
            {
                slang::Attribute* attribute = variable->getUserAttributeByIndex(attributeIndex);

                for (uint32 i = 0; (1 << i) < static_cast<uint32>(ShaderParamFlags::MAX); ++i)
                {
                    ShaderParamFlags flag = static_cast<ShaderParamFlags>(1 << i);
                    if (ShaderArtifactUtil::IsAttribute(attribute, GetShaderParamAttributeChar(flag)))
                    {
                        currentFlags = EnumAddFlags(currentFlags, flag);
                    }
                }
            }
            return currentFlags;
        }

        bool GetPackedValueSize(slang::TypeReflection* pType, uint32& size)
        {
            if (!pType)
                return false;
            const auto kind = pType->getKind();
            if (kind == slang::TypeReflection::Kind::Struct)
            {
                uint64 total = 0;
                for (uint32 index = 0; index < pType->getFieldCount(); index++)
                {
                    uint32 fieldSize;
                    if (!GetPackedValueSize(pType->getFieldByIndex(index)->getType(), fieldSize))
                        return false;
                    total += fieldSize;
                }
                if (total > Max_uint32)
                    return false;
                size = static_cast<uint32>(total);
                return true;
            }
            if (kind == slang::TypeReflection::Kind::Resource)
            {
                size = 0;
                return true;
            }
            slang::TypeReflection* scalar     = kind == slang::TypeReflection::Kind::Enum ? pType->getElementType() : pType;
            const auto             scalarType = scalar ? scalar->getScalarType() : slang::TypeReflection::ScalarType::None;
            if (scalarType != slang::TypeReflection::ScalarType::Bool && scalarType != slang::TypeReflection::ScalarType::Int32 && scalarType != slang::TypeReflection::ScalarType::UInt32 &&
                scalarType != slang::TypeReflection::ScalarType::Float32)
                return false;
            size = 4;
            if (kind == slang::TypeReflection::Kind::Vector)
                size *= static_cast<uint32>(pType->getElementCount());
            else if (kind == slang::TypeReflection::Kind::Matrix)
                size *= pType->getRowCount() * pType->getColumnCount();
            else if (kind != slang::TypeReflection::Kind::Scalar && kind != slang::TypeReflection::Kind::Enum)
                return false;
            return true;
        }

        bool ReadParameter(ShaderParamFlags currentFlags, slang::VariableReflection* pVariable, const String& path, const String& parentPath, bool inheritedReadOnly, const byte* pInheritedValue, List<MaterialParameterDeclaration>& parameters, String& error)
        {
            if (!pVariable || !pVariable->getType() || pVariable->findModifier(slang::Modifier::Static) || pVariable->findModifier(slang::Modifier::Const))
            {
                error = SE_TEXT("Material parameters require non-static, non-const variables: ") + path;
                return false;
            }
            MaterialParameterDeclaration parameter;
            parameter.ShaderName = StringID(path);
            parameter.ParentPath = parentPath;
            parameter.Name       = String(pVariable->getName());
            parameter.IsReadOnly = inheritedReadOnly || EnumHasAnyFlags(currentFlags, ShaderParamFlags::ShaderReadOnly);
            bool isColor         = EnumHasAnyFlags(currentFlags, ShaderParamFlags::ShaderColorParam);

            slang::TypeReflection*      type = pVariable->getType();
            const auto                  kind = type->getKind();
            Slang::ComPtr<slang::IBlob> typeName;
            if (!SLANG_SUCCEEDED(type->getFullName(typeName.writeRef())) || !typeName)
            {
                error = SE_TEXT("Cannot reflect material parameter type: ") + path;
                return false;
            }
            parameter.TypeName = String(static_cast<const char*>(typeName->getBufferPointer()), typeName->getBufferSize());

            if (kind == slang::TypeReflection::Kind::Struct)
            {
                parameter.Type = ShaderParameterType::Struct;
            }
            else if (kind == slang::TypeReflection::Kind::Enum)
            {
                const auto underlying = type->getElementType()->getScalarType();
                const bool flags  = type->findAttributeByName("Flags") != nullptr;
                if ((flags && underlying != slang::TypeReflection::ScalarType::UInt32) || (!flags && underlying != slang::TypeReflection::ScalarType::Int32))
                {
                    error = SE_TEXT("Enums require int and Flags require uint: ") + path;
                    return false;
                }
                parameter.Type       = flags ? ShaderParameterType::Flags : ShaderParameterType::Enum;
                parameter.IsUnsigned = flags;
                for (uint32 index = 0; index < type->getFieldCount(); index++)
                {
                    slang::VariableReflection*  option = type->getFieldByIndex(index);
                    Slang::ComPtr<slang::IBlob> value;
                    if (!SLANG_SUCCEEDED(option->getDefaultValueBlob(value.writeRef())) || !value || value->getBufferSize() != sizeof(uint32))
                    {
                        error = SE_TEXT("Cannot reflect enum option: ") + path;
                        return false;
                    }
                    uint32 bits;
                    Platform::MemoryCopy(&bits, value->getBufferPointer(), sizeof(bits));
                    parameter.EnumNames.Add(String(option->getName()));
                    parameter.EnumValues.Add(bits);
                }
            }
            else if (kind == slang::TypeReflection::Kind::Scalar)
            {
                switch (type->getScalarType())
                {
                    case slang::TypeReflection::ScalarType::Bool:
                        parameter.Type = ShaderParameterType::Bool;
                        break;
                    case slang::TypeReflection::ScalarType::Int32:
                        parameter.Type = ShaderParameterType::Integer;
                        break;
                    case slang::TypeReflection::ScalarType::Float32:
                        parameter.Type = ShaderParameterType::Float;
                        break;
                    default:
                        break;
                }
            }
            else if (kind == slang::TypeReflection::Kind::Vector && type->getScalarType() == slang::TypeReflection::ScalarType::Float32)
            {
                switch (type->getElementCount())
                {
                    case 2:
                        parameter.Type = ShaderParameterType::Vector2;
                        break;
                    case 3:
                        parameter.Type = ShaderParameterType::Vector3;
                        break;
                    case 4:
                        parameter.Type = ShaderParameterType::Vector4;
                        break;
                    default:
                        break;
                }
            }
            else if (kind == slang::TypeReflection::Kind::Matrix && type->getScalarType() == slang::TypeReflection::ScalarType::Float32 && type->getRowCount() == 4 && type->getColumnCount() == 4)
            {
                parameter.Type = ShaderParameterType::Matrix;
            }
            else if (kind == slang::TypeReflection::Kind::Resource && type->getResourceAccess() == SLANG_RESOURCE_ACCESS_READ)
            {
                if (type->getResourceShape() == SLANG_TEXTURE_2D)
                    parameter.Type = ShaderParameterType::Texture;
                else if (type->getResourceShape() == SLANG_TEXTURE_CUBE)
                    parameter.Type = ShaderParameterType::CubeTexture;
            }

            if (isColor)
            {
                if (parameter.Type != ShaderParameterType::Vector4)
                {
                    error = SE_TEXT("ShadeColorParam requires float4: ") + path;
                    return false;
                }
                parameter.Type = ShaderParameterType::Color;
            }

            if (parameter.Type == ShaderParameterType::Invalid)
            {
                error = SE_TEXT("Unsupported material parameter type: ") + path;
                return false;
            }

            uint32 packedSize;
            if (!GetPackedValueSize(type, packedSize))
            {
                error = SE_TEXT("Unsupported aggregate initializer: ") + path;
                return false;
            }

            Slang::ComPtr<slang::IBlob> initialValue;
            const byte*                 data = pInheritedValue;
            if (!data && packedSize != 0)
            {
                if (!SLANG_SUCCEEDED(pVariable->getDefaultValueBlob(initialValue.writeRef())) || (initialValue && initialValue->getBufferSize() != packedSize))
                {
                    error = SE_TEXT("Cannot reflect material parameter initializer: ") + path;
                    return false;
                }
                if (initialValue)
                {
                    data = static_cast<const byte*>(initialValue->getBufferPointer());
                }
            }
            const uint32 valueSize = parameter.GetValueSize();
            if (valueSize != 0)
            {
                parameter.DefaultValue.Allocate(valueSize);
                if (data)
                {
                    Platform::MemoryCopy(parameter.DefaultValue.Get(), data, valueSize);
                }
                else
                {
                    Platform::MemoryClear(parameter.DefaultValue.Get(), valueSize);
                }

                if (parameter.Type == ShaderParameterType::Enum || parameter.Type == ShaderParameterType::Flags)
                {
                    uint32 bits;
                    Platform::MemoryCopy(&bits, parameter.DefaultValue.Get(), sizeof(bits));
                    if (!parameter.IsEnumValueValid(bits))
                    {
                        error = SE_TEXT("Invalid enum initializer: ") + path;
                        return false;
                    }
                }
            }

            for (const MaterialParameterDeclaration& existing : parameters)
            {
                if (existing.ShaderName == parameter.ShaderName)
                {
                    error = SE_TEXT("Duplicate material parameter: ") + path;
                    return false;
                }
            }

            const bool readOnly = parameter.IsReadOnly;
            parameters.Add(MoveTemp(parameter));
            if (kind == slang::TypeReflection::Kind::Struct)
            {
                uint32 offset = 0;
                for (uint32 index = 0; index < type->getFieldCount(); index++)
                {
                    slang::VariableReflection* field = type->getFieldByIndex(index);

                    currentFlags = GetVariableFlags(field);
                    String childPath = path + SE_TEXT(".") + String(field->getName());
                    const byte* childData = data ? data + offset : nullptr;

                    uint32 fieldSize;
                    if (!GetPackedValueSize(field->getType(), fieldSize) || !ReadParameter(currentFlags, field, childPath, path, readOnly, childData, parameters, error))
                    {
                        return false;
                    }
                    offset += fieldSize;
                }
            }

            return true;
        }

		bool ReadOutputControlPoints(slang::IGlobalSession* globalSession, slang::ProgramLayout* layout, const int32 entryPointIndex, const ShaderProgramStageDeclaration& stage, int32& outputControlPoints, String& error)
		{
			outputControlPoints = 0;
			if (stage.Stage != ShaderStage::Hull)
			{
				return true;
			}
			if (globalSession == nullptr || layout == nullptr)
			{
				error = SE_TEXT("Hull shader output control points require Slang reflection.");
				return false;
			}

			slang::EntryPointReflection* entryPoint = layout->getEntryPointByIndex(entryPointIndex);
			if (entryPoint == nullptr || entryPoint->getFunction() == nullptr)
			{
				error = String::Format(SE_TEXT("Hull shader entry point reflection is missing: {0}"), stage.EntryPoint);
				return false;
			}

			slang::Attribute* attribute = entryPoint->getFunction()->findUserAttributeByName(globalSession, "outputcontrolpoints");
			if (attribute == nullptr)
			{
                error = String::Format(SE_TEXT("Hull shader entry point requires [outputcontrolpoints(N)]: "), stage.EntryPoint);
				return false;
			}
			if (attribute->getArgumentCount() != 1)
			{
                error = String::Format(SE_TEXT("Hull shader [outputcontrolpoints] must have one integer argument: "), stage.EntryPoint);
				return false;
			}

			int value = 0;
			if (!SLANG_SUCCEEDED(attribute->getArgumentValueInt(0, &value)) || value <= 0 || value > 32)
			{
                error = String::Format(SE_TEXT("Hull shader [outputcontrolpoints] must be in range 1-32: "), stage.EntryPoint);
				return false;
			}
			outputControlPoints = static_cast<int32>(value);
			return true;
		}

		const char* GetProfileName(const ShaderProfile profile)
		{
			switch (profile)
			{
			case ShaderProfile::DirectX_SM4:
				return "sm_4_0";
			case ShaderProfile::DirectX_SM5:
			case ShaderProfile::Vulkan_SM5:
			case ShaderProfile::PS4:
				return "sm_5_0";
			case ShaderProfile::DirectX_SM6:
			case ShaderProfile::PS5:
				return "sm_6_0";
			case ShaderProfile::GLSL_410:
				return "glsl_410";
			case ShaderProfile::GLSL_440:
				return "glsl_440";
			default:
				ENGINE_UNREACHABLE_CODE();
				return "";
			}
		}

		void SplitMacroGroup(const StringAnsi& raw, ShaderMacroGroup& group)
		{
			group.Members.Clear();
			int32 begin = 0;
			while (begin <= raw.Length())
			{
				int32 end = begin;
				while (end < raw.Length() && raw.Get()[end] != SE_TEXT(','))
				{
					end++;
				}
				int32 left = begin;
				int32 right = end;
				while (left < right && (raw.Get()[left] == SE_TEXT(' ') || raw.Get()[left] == SE_TEXT('\t') || raw.Get()[left] == SE_TEXT('\r') || raw.Get()[left] == SE_TEXT('\n')))
				{
					left++;
				}
				while (right > left && (raw.Get()[right - 1] == SE_TEXT(' ') || raw.Get()[right - 1] == SE_TEXT('\t') || raw.Get()[right - 1] == SE_TEXT('\r') || raw.Get()[right - 1] == SE_TEXT('\n')))
				{
					right--;
				}
                group.Members.Add(raw.Substring(left, right - left).ToString());
                if (end == raw.Length())
				{
					break;
				}
				begin = end + 1;
			}
			group.DefaultMember = group.Members.Count() > 0 ? group.Members[0] : String::Empty;
		}

        bool DiscoverMaterial(slang::IModule* pModule, ShaderCompileMaterial& material, String& error)
        {
            slang::DeclReflection* declarations = pModule->getModuleReflection();
            for (uint32 index = 0; index < declarations->getChildrenCount(); index++)
            {
                slang::DeclReflection* declaration = declarations->getChild(index);
                if (!declaration || declaration->getKind() != slang::DeclReflection::Kind::Struct)
                {
                    continue;
                }
                slang::TypeReflection* type = declaration->getType();
                if (!ShaderArtifactUtil::HasAttribute(type, "ShadeMaterial"))
                {
                    continue;
                }

                const char* names[] = {"ShadeMaterialDomain", "ShadeMaterialBlendMode", "ShadeMaterialShadingModel", "ShadeMaterialCullMode"};
                const int32 maximum[] = {7, 3, 3, 2};
                int32 values[4] = {};
                bool found[4] = {};
                for (uint32 attributeIndex = 0; attributeIndex < type->getUserAttributeCount(); attributeIndex++)
                {
                    slang::Attribute* attribute = type->getUserAttributeByIndex(attributeIndex);
                    for (int32 field = 0; field < 4; field++)
                    {
                        if (!ShaderArtifactUtil::IsAttribute(attribute, names[field]))
                        {
                            continue;
                        }
                        if (found[field] || attribute->getArgumentCount() != 1 || !ShaderArtifactUtil::ReadAttributeInt(attribute, 0, values[field]) || values[field] < 0 || values[field] > maximum[field])
                        {
                            error = String::Format(SE_TEXT("Invalid or duplicated material attribute: {0}"), StringAnsiView(names[field]));
                            return false;
                        }
                        found[field] = true;
                    }
                    if (ShaderArtifactUtil::IsAttribute(attribute, "ShaderMaterialMacroGroup"))
                    {
                        ShaderMacroGroup group;
                        String members;
                        if (attribute->getArgumentCount() != 2 || !ShaderArtifactUtil::ReadAttributeString(attribute, 0, group.Name) || !ShaderArtifactUtil::ReadAttributeString(attribute, 1, members))
                        {
                            error = SE_TEXT("MAT_VARIANT requires a group name and member list.");
                            return false;
                        }
                        SplitMacroGroup(StringAnsi(members), group);
                        if (group.Name == SE_TEXT("INSTANCING"))
                        {
                            error = SE_TEXT("INSTANCING is controlled by the renderer and cannot be exposed by MAT_VARIANT.");
                            return false;
                        }
                        material.MaterialVariantGroups.Add(group);
                    }
                }
                for (int32 field = 0; field < 4; field++)
                {
                    if (!found[field])
                    {
                        error = String::Format(SE_TEXT("Missing required material attribute: {0}"), StringAnsiView(names[field]));
                        return false;
                    }
                }
                material.Domain = static_cast<MaterialDomain>(values[0]);
                material.BlendMode = static_cast<MaterialBlendMode>(values[1]);
                material.ShadingModel = static_cast<MaterialShadingModel>(values[2]);
                material.CullMode = static_cast<CullMode>(values[3]);
                if (!ShaderVariantPlanner::ValidateGroups(material.MaterialVariantGroups, error))
                {
                    return false;
                }
                
                return true;
            }
            return false;
        }

        bool ValidateMaterialDeclaration(const ShaderCompileMaterial& first, slang::IModule* pModule, String& error)
        {
            ShaderCompileMaterial validMaterial;

            if (!DiscoverMaterial(pModule, validMaterial, error))
            {
                return false;
            }

            if (first.Domain != validMaterial.Domain ||
                first.BlendMode != validMaterial.BlendMode ||
                first.ShadingModel != validMaterial.ShadingModel ||
                first.CullMode != validMaterial.CullMode ||
                first.MaterialVariantGroups.Count() != validMaterial.MaterialVariantGroups.Count())
            {
                return false;
            }
            
            // Variant identity is group=member. Declaration order may differ under variant macros.
            for (const ShaderMacroGroup& group : first.MaterialVariantGroups)
            {
                const ShaderMacroGroup* match = nullptr;
                for (const ShaderMacroGroup& candidate : validMaterial.MaterialVariantGroups)
                {
                    if (candidate.Name == group.Name)
                    {
                        match = &candidate;
                        break;
                    }
                }
                if (!match || match->Members.Count() != group.Members.Count())
                {
                    return false;
                }
                for (const String& member : group.Members)
                {
                    if (!match->Members.Contains(member))
                    {
                        return false;
                    }
                }
            }
            return true;
        }

		bool HasStage(const ShaderProgramDeclaration& program, const ShaderStage stage)
		{
			for (int32 i = 0; i < program.Stages.Count(); i++)
			{
				if (program.Stages[i].Stage == stage)
				{
					return true;
				}
			}
			return false;
		}

		bool ValidateStageContract(const ShaderProgramDeclaration& program, String& error)
		{
			for (int32 i = 0; i < program.Stages.Count(); i++)
			{
				for (int32 j = i + 1; j < program.Stages.Count(); j++)
				{
					if (program.Stages[i].Stage == program.Stages[j].Stage)
					{
                        error = String::Format(SE_TEXT("Shader program has duplicated stage: {0}"),
                                               StringView(ToString(program.Stages[i].Stage)));
						return false;
					}
				}
			}

			const bool hasCS = HasStage(program, ShaderStage::Compute);
			if (hasCS)
			{
				if (program.Stages.Count() != 1)
				{
					error = SE_TEXT("Compute shader program can only contain CS.");
					return false;
				}
				return true;
			}

			if (!HasStage(program, ShaderStage::Vertex))
			{
				error = SE_TEXT("Graphics shader program must contain VS.");
				return false;
			}
			if (!HasStage(program, ShaderStage::Pixel))
			{
				error = SE_TEXT("Graphics shader program must contain PS.");
				return false;
			}
			const bool hasHS = HasStage(program, ShaderStage::Hull);
			const bool hasDS = HasStage(program, ShaderStage::Domain);
			if (hasHS != hasDS)
			{
				error = SE_TEXT("HS and DS must appear together.");
				return false;
			}
			return true;
		}

		bool DiscoverPrograms(slang::IModule* module, List<ShaderProgramDeclaration>& programs, String& error)
		{
			programs.Clear();
			if (module == nullptr)
			{
				error = SE_TEXT("Slang module is null.");
				return false;
			}

			slang::DeclReflection* moduleDecl = module->getModuleReflection();
			if (moduleDecl == nullptr)
			{
				error = SE_TEXT("Slang module reflection is null.");
				return false;
			}

			for (unsigned int childIndex = 0; childIndex < moduleDecl->getChildrenCount(); childIndex++)
			{
				slang::DeclReflection* child = moduleDecl->getChild(childIndex);
				if (child == nullptr || child->getKind() != slang::DeclReflection::Kind::Struct)
				{
					continue;
				}

				slang::TypeReflection* type = child->getType();
                if (!ShaderArtifactUtil::HasAttribute(type, "ShaderProgram"))
                {
					continue;
				}

				const char* programName = child->getName();
				if (programName == nullptr || programName[0] == '\0')
				{
					error = SE_TEXT("SHADER_PROGRAM declaration has empty name.");
					return false;
				}

				ShaderProgramDeclaration program;
				program.ProgramId = String(programName);

				for (int32 existingIndex = 0; existingIndex < programs.Count(); existingIndex++)
				{
					if (programs[existingIndex].ProgramId == program.ProgramId)
					{
						error = SE_TEXT("Duplicated SHADER_PROGRAM name: ") + program.ProgramId;
						return false;
					}
				}

				for (unsigned int attrIndex = 0; attrIndex < type->getUserAttributeCount(); attrIndex++)
				{
					slang::Attribute* attribute = type->getUserAttributeByIndex(attrIndex);
                    if (ShaderArtifactUtil::IsAttribute(attribute, "ShaderStage"))
                    {
						if (attribute->getArgumentCount() != 2)
						{
                            error = SE_TEXT("ShaderStage attribute must have stage and entry arguments.");
                            return false;
						}
						size_t stageSize = 0;
						size_t entrySize = 0;
						const char* stageText = attribute->getArgumentValueString(0, &stageSize);
						const char* entryText = attribute->getArgumentValueString(1, &entrySize);
						if (stageText == nullptr || entryText == nullptr)
						{
                            error = SE_TEXT("ShaderStage attribute has invalid string argument.");
                            return false;
						}

						ShaderProgramStageDeclaration stageDecl;
                        const StringAnsi            stageName(stageText, stageSize);
                        if (!ParseShaderStage(stageName.Get(), stageDecl.Stage))
						{
                            error = String::Format(SE_TEXT("Unknown shader stage declared on program: {0}"), program.ProgramId);
							return false;
						}
                        stageDecl.EntryPoint = StringAnsi(entryText, entrySize);
						if (stageDecl.EntryPoint.IsEmpty())
						{
                            error = String::Format(SE_TEXT("Shader stage entry point is empty on program: {0}"), program.ProgramId);
							return false;
						}
						program.Stages.Add(stageDecl);
					}
                    else if (ShaderArtifactUtil::IsAttribute(attribute, "ShaderMacroGroup"))
                    {
                        if (attribute->getArgumentCount() != 2)
                        {
                            error = SE_TEXT("ShaderMacroGroup attribute must have name and members string arguments.");
                            return false;
						}
                        size_t      nameSize  = 0;
                        size_t macroSize = 0;
                        const char* nameText  = attribute->getArgumentValueString(0, &nameSize);
                        const char* macroText = attribute->getArgumentValueString(1, &macroSize);
                        if (nameText == nullptr || macroText == nullptr)
                        {
                            error = SE_TEXT("ShaderMacroGroup attribute has invalid string argument.");
                            return false;
						}
						ShaderMacroGroup group;
                        group.Name = StringAnsi(nameText, nameSize).ToString();
                        SplitMacroGroup(StringAnsi(macroText, macroSize), group);
						if (group.Members.Count() == 0)
						{
							error = SE_TEXT("PROGRAM_MACRO group is empty on program: ") + program.ProgramId;
							return false;
						}
						program.VariantGroups.Add(group);
					}
				}

                if (!ShaderVariantPlanner::ValidateGroups(program.VariantGroups, error) || !ValidateStageContract(program, error))
                {
					error = program.ProgramId + SE_TEXT(": ") + error;
					return false;
				}
				programs.Add(program);
			}

			if (programs.Count() == 0)
			{
				error = SE_TEXT("No SHADER_PROGRAM declarations found in root module scope.");
				return false;
			}

			return true;
		}

		bool SameProgramShape(const ShaderProgramDeclaration& a, const ShaderProgramDeclaration& b)
		{
			if (a.ProgramId != b.ProgramId || a.Stages.Count() != b.Stages.Count() ||
				a.VariantGroups.Count() != b.VariantGroups.Count())
			{
				return false;
			}
			for (int32 i = 0; i < a.Stages.Count(); i++)
			{
				if (a.Stages[i].Stage != b.Stages[i].Stage || a.Stages[i].EntryPoint != b.Stages[i].EntryPoint)
				{
					return false;
				}
			}
			for (int32 groupIndex = 0; groupIndex < a.VariantGroups.Count(); groupIndex++)
			{
                if (a.VariantGroups[groupIndex].Name != b.VariantGroups[groupIndex].Name || a.VariantGroups[groupIndex].Members.Count() != b.VariantGroups[groupIndex].Members.Count())
                {
					return false;
				}
				for (int32 memberIndex = 0; memberIndex < a.VariantGroups[groupIndex].Members.Count(); memberIndex++)
				{
					if (a.VariantGroups[groupIndex].Members[memberIndex] != b.VariantGroups[groupIndex].Members[memberIndex])
					{
						return false;
					}
				}
			}
			return true;
		}

		ShaderProgramDeclaration* FindProgram(List<ShaderProgramDeclaration>& programs, const String& programId)
		{
			for (int32 i = 0; i < programs.Count(); i++)
			{
				if (programs[i].ProgramId == programId)
				{
					return &programs[i];
				}
			}
			return nullptr;
		}

		bool PlanProgramVariants(const ShaderCompileRequest& request, 
		    const ShaderProgramDeclaration& program,
		    List<ShaderVariantPlan>& variants, 
		    String& error)
		{
			variants.Clear();

			if (request.VariantSelections.Count() == 0)
			{
				return ShaderVariantPlanner::BuildAll(program.VariantGroups, variants, error);
			}

			for (int32 variantIndex = 0; variantIndex < request.VariantSelections.Count(); variantIndex++)
			{
                const ShaderVariants& group = request.VariantSelections[variantIndex];
                ShaderVariantPlan plan;

                if (!ShaderVariantPlanner::Normalize(program.VariantGroups, group, plan, error, false))
                {
					return false;
				}

				bool duplicated = false;
				for (int32 i = 0; i < variants.Count(); i++)
				{
					if (variants[i].VariantID == plan.VariantID)
					{
						duplicated = true;
						break;
					}
				}

				if (!duplicated)
				{
					variants.Add(plan);
				}
			}
			return true;
		}

        void PrepareModuleSource(const ShaderCompileRequest& request, StringAnsi& sourcePath, StringAnsi& sourceCode)
        {
            String languageDefinePath = EngineContext::StartupFolder / SE_TEXT("Shaders/_LanguageDefine");
            FileSystem::NormalizePath(languageDefinePath);

            List<String> includePaths;
            FileSystem::DirectoryGetFiles(includePaths, languageDefinePath, SE_TEXT("*.slangh"), DirectorySearchOption::TopOnly);
            Sorting::QuickSort(includePaths, [](const String& a, const String& b) {
                return a < b;
            });

            sourcePath = StringAnsi(request.SourcePath);
            if (sourcePath.IsEmpty())
            {
                sourcePath = "memory.slang";
            }

            StringAnsi lineSourcePath(sourcePath);
            lineSourcePath.Replace("\\", "\\\\");
            lineSourcePath.Replace("\"", "\\\"");

            sourceCode = StringAnsi::Empty;
            for (String& includePath : includePaths)
            {
                FileSystem::NormalizePath(includePath);
                FileSystem::PathRemoveRelativeParts(includePath);
                sourceCode += StringAnsi::Format("#include \"{0}\"\n", StringAnsi(includePath));
            }
            sourceCode += StringAnsi::Format("#line 1 \"{0}\"\n{1}",
                lineSourcePath,
                StringAnsiView(request.SourceCode, request.SourceCodeLength));
        }

        slang::IModule* LoadModule(slang::ISession* session, const StringAnsi& sourcePath, const StringAnsi& sourceCode, Slang::ComPtr<slang::IBlob>& diagnostics)
        {
            return session->loadModuleFromSourceString("SolarShaderModule", sourcePath.Get(), sourceCode.Get(), diagnostics.writeRef());
        }

		bool ValidateReflectionConstraints(slang::ProgramLayout* layout, String& error)
		{
			if (layout == nullptr)
			{
				error = SE_TEXT("Slang ProgramLayout is null.");
				return false;
			}

			for (unsigned int parameterIndex = 0; parameterIndex < layout->getParameterCount(); parameterIndex++)
			{
				slang::VariableLayoutReflection* parameter = layout->getParameterByIndex(parameterIndex);
				if (parameter == nullptr)
				{
					continue;
				}

				for (unsigned int categoryIndex = 0; categoryIndex < parameter->getCategoryCount(); categoryIndex++)
				{
					if (parameter->getCategoryByIndex(categoryIndex) == slang::ParameterCategory::PushConstantBuffer)
					{
						error = SE_TEXT("Push Constant is not supported by SolarEngine Slang offline compiler.");
						return false;
					}
				}
			}
			return true;
		}
	}

	void SlangShaderCompiler::AddDiagnostic(const String& text)
	{
		if (text.IsEmpty())
		{
			return;
		}
		if (!m_Diagnostics.IsEmpty())
		{
			m_Diagnostics += SE_TEXT("\n");
		}
		m_Diagnostics += text;
	}

	void SlangShaderCompiler::AddSlangDiagnostics(void* diagnosticsBlob)
	{
		slang::IBlob* blob = static_cast<slang::IBlob*>(diagnosticsBlob);
		if (blob == nullptr || blob->getBufferPointer() == nullptr || blob->getBufferSize() == 0)
		{
			return;
		}
        AddDiagnostic(String((const char*)blob->getBufferPointer(), blob->getBufferSize()));
	}

	ShaderCompileResult SlangShaderCompiler::Compile(const ShaderCompileRequest& request)
	{
		m_Diagnostics = String::Empty;

		ShaderCompileResult result;
		result.Success = false;

		if (request.SourceCode == nullptr || request.SourceCodeLength <= 0)
		{
			AddDiagnostic(SE_TEXT("Missing Slang shader source."));
			result.CompileMessage = m_Diagnostics;
			return result;
		}
		if (request.Targets.Count() == 0)
		{
			AddDiagnostic(SE_TEXT("Missing shader compile target."));
			result.CompileMessage = m_Diagnostics;
			return result;
		}

        StringAnsi sourcePath;
        StringAnsi sourceCode;
        PrepareModuleSource(request, sourcePath, sourceCode);

		Slang::ComPtr<slang::IGlobalSession> globalSession;
		if (!SLANG_SUCCEEDED(slang::createGlobalSession(globalSession.writeRef())))
		{
			AddDiagnostic(SE_TEXT("Failed to create Slang global session."));
			result.CompileMessage = m_Diagnostics;
			return result;
		}

		Slang::ComPtr<SlangShaderFileSystem> fileSystem = Slang::ComPtr<SlangShaderFileSystem>(Slang::INIT_ATTACH, new SlangShaderFileSystem(GetRootFilesPath()));

        auto failedCompilation = [&]()
        {
            result.SourceDependencies = fileSystem->GetLoadedFiles();
            result.Parameters.Clear();
            result.CompileMessage = m_Diagnostics;
            return MoveTemp(result);
        };

		ShaderVariantPlan baselineVariant;
		Slang::ComPtr<slang::ISession> baselineSession;
        String error;
		// 第一次加载 Module 时不带任何 Variant 宏，只用于发现根 Module 中稳定声明的 Program/Stage/Macro。
		if (!CreateSession(globalSession, *fileSystem, request.Targets[0], baselineVariant, baselineSession, error))
		{
			AddDiagnostic(error);
			return failedCompilation();
		}

		Slang::ComPtr<slang::IBlob> baselineDiagnostics;
		slang::IModule* baselineModule = LoadModule(baselineSession, sourcePath, sourceCode, baselineDiagnostics);
		AddSlangDiagnostics(baselineDiagnostics);
		if (baselineModule == nullptr)
		{
			AddDiagnostic(SE_TEXT("Failed to load Slang module for baseline discovery."));
			return failedCompilation();
		}

	    ShaderCompileMaterial materialInfo;
        if (request.CompileMaterialParameter)
        {
            slang::DeclReflection* declarations = baselineModule->getModuleReflection();
            for (uint32 index = 0; index < declarations->getChildrenCount(); index++)
            {
                slang::DeclReflection* declaration = declarations->getChild(index);
                if (!declaration || declaration->getKind() != slang::DeclReflection::Kind::Variable)
                {
                    continue;
                }

                slang::VariableReflection* variable = declaration->asVariable();

                ShaderParamFlags currentFlags = GetVariableFlags(variable);

                if (!EnumHasAnyFlags(currentFlags, ShaderParamFlags::ShaderParam | ShaderParamFlags::ShaderColorParam))
                {
                    continue;
                }

                if (!ReadParameter(currentFlags, variable, String(variable->getName()), String::Empty, false, nullptr, result.Parameters, error))
                {
                    result.Parameters.Clear();
                    AddDiagnostic(error);
                    return failedCompilation();
                }
            }
            
            if (!DiscoverMaterial(baselineModule, materialInfo, error))
            {
                AddDiagnostic(error);
                return failedCompilation();
            }
        }

		List<ShaderProgramDeclaration> baselinePrograms;
		if (!DiscoverPrograms(baselineModule, baselinePrograms, error))
		{
			AddDiagnostic(error);
			return failedCompilation();
		}
	    
		ShaderArtifact artifact;

        artifact.CompilerBuildTag = String::Format(SE_TEXT("SolarSlangCompiler/1;Slang/{0};SLC2/{1}"), StringAnsiView(SLANG_TAG_VERSION), StringUtils::ToString(artifact.Version));

        List<ShaderVariantPlan> variants;
        for (const ShaderProgramDeclaration& baselineProgram : baselinePrograms)
        {
            variants.Clear();

			if (!PlanProgramVariants(request, baselineProgram, variants, error))
			{
				AddDiagnostic(error);
				return failedCompilation();
			}

			if (variants.Count() == 0)
			{
				continue;
			}

			ShaderProgramRecord programRecord;
			programRecord.ProgramId = baselineProgram.ProgramId;
			programRecord.VariantGroups = baselineProgram.VariantGroups;
			List<VertexInputSignatureElement> programVertexSignature;
			bool hasProgramVertexSignature = false;

			for (int32 targetIndex = 0; targetIndex < request.Targets.Count(); targetIndex++)
			{
                const ShaderProfile& target = request.Targets[targetIndex];

				ShaderTargetRecord targetRecord;
				targetRecord.Target = target;
				List<VertexInputSignatureElement> targetVertexSignature;
				bool hasTargetVertexSignature = false;

				for (int32 variantIndex = 0; variantIndex < variants.Count(); variantIndex++)
				{
					const ShaderVariantPlan& variant = variants[variantIndex];
					Slang::ComPtr<slang::ISession> session;
					// 每个 Target/Variant 使用独立 Session，使宏定义、目标格式和 ShaderModel 互不串扰。
					if (!CreateSession(globalSession, *fileSystem, target, variant, session, error))
					{
						AddDiagnostic(error);
						return failedCompilation();
					}

					Slang::ComPtr<slang::IBlob> moduleDiagnostics;
					slang::IModule* module = LoadModule(session, sourcePath, sourceCode, moduleDiagnostics);
					AddSlangDiagnostics(moduleDiagnostics);
					if (module == nullptr)
					{
						AddDiagnostic(String::Format(SE_TEXT("Failed to load Slang module for variant: {0}"), variant.VariantID.ToString()));
						return failedCompilation();
					}
				    
				    if (request.CompileMaterialParameter && !ValidateMaterialDeclaration(materialInfo, module, error))
				    {
				        AddDiagnostic(SE_TEXT("Variant-controlled material configuration or variant member sets are not allowed."));
				        return failedCompilation();
				    }    

					List<ShaderProgramDeclaration> variantPrograms;
					// Variant 环境会重新加载 Module，但不允许宏改变 Program 声明形状，只允许改变 shader 实现代码。
					if (!DiscoverPrograms(module, variantPrograms, error))
					{
						AddDiagnostic(error);
						return failedCompilation();
					}

					ShaderProgramDeclaration* variantProgram = FindProgram(variantPrograms, baselineProgram.ProgramId);
					if (variantProgram == nullptr || !SameProgramShape(baselineProgram, *variantProgram))
					{
                        AddDiagnostic(String::Format(SE_TEXT("Variant-controlled Program/Stage/Macro declarations are not allowed: {0}") ,baselineProgram.ProgramId));
						return failedCompilation();
					}

					List<slang::IComponentType*> components;
					components.Add(module);
					List<Slang::ComPtr<slang::IEntryPoint>> entryPoints;
					entryPoints.Resize(baselineProgram.Stages.Count());
					for (int32 stageIndex = 0; stageIndex < baselineProgram.Stages.Count(); stageIndex++)
					{
						const ShaderProgramStageDeclaration& stage = baselineProgram.Stages[stageIndex];
						Slang::ComPtr<slang::IBlob> entryDiagnostics;
						const StringAnsi entryName(stage.EntryPoint);
                        if (!SLANG_SUCCEEDED(module->findAndCheckEntryPoint(entryName.Get(),
                                                                           ShaderArtifactUtil::ToSlangStage(stage.Stage),
                                                                           entryPoints[stageIndex].writeRef(),
                                                                           entryDiagnostics.writeRef())))
                        {
                            AddSlangDiagnostics(entryDiagnostics);
                            AddDiagnostic(String::Format(SE_TEXT("Failed to find or check entry point: {0}"), stage.EntryPoint));
                            return failedCompilation();
                        }
						components.Add(entryPoints[stageIndex]);
					}

					Slang::ComPtr<slang::IComponentType> composite;
					Slang::ComPtr<slang::IBlob> compositeDiagnostics;
					if (!SLANG_SUCCEEDED(session->createCompositeComponentType(components.Get(), (SlangInt)components.Count(), composite.writeRef(), compositeDiagnostics.writeRef())))
					{
						AddSlangDiagnostics(compositeDiagnostics);
						AddDiagnostic(SE_TEXT("Failed to create Slang composite component."));
						return failedCompilation();
					}

					Slang::ComPtr<slang::IComponentType> linked;
					Slang::ComPtr<slang::IBlob> linkDiagnostics;
					if (!SLANG_SUCCEEDED(composite->link(linked.writeRef(), linkDiagnostics.writeRef())))
					{
						AddSlangDiagnostics(linkDiagnostics);
						AddDiagnostic(SE_TEXT("Failed to link Slang component."));
						return failedCompilation();
					}

					Slang::ComPtr<slang::IBlob> layoutDiagnostics;
					slang::ProgramLayout* layout = linked->getLayout(0, layoutDiagnostics.writeRef());
					AddSlangDiagnostics(layoutDiagnostics);
					if (layout == nullptr)
					{
						AddDiagnostic(SE_TEXT("Failed to get Slang program layout."));
						return failedCompilation();
					}
					if (!ValidateReflectionConstraints(layout, error))
					{
						AddDiagnostic(error);
						return failedCompilation();
					}

					ShaderVariantRecord variantRecord;
                    variantRecord.VariantID = variant.VariantID;
					List<ShaderStage> reflectionStages;
					reflectionStages.Resize(baselineProgram.Stages.Count());
					for (int32 stageIndex = 0; stageIndex < baselineProgram.Stages.Count(); stageIndex++)
					{
						reflectionStages[stageIndex] = baselineProgram.Stages[stageIndex].Stage;
					}
					// linked component 已经完成当前 Target/Variant 的组合，编译期在这里固化运行时所需的反射 IR。
					if (!BuildReflection(linked, reflectionStages, 0, layout, variantRecord.Layout, error))
					{
						AddDiagnostic(error);
						return failedCompilation();
					}

					for (int32 stageIndex = 0; stageIndex < baselineProgram.Stages.Count(); stageIndex++)
					{
						Slang::ComPtr<slang::IBlob> code;
						Slang::ComPtr<slang::IBlob> codeDiagnostics;
						if (!SLANG_SUCCEEDED(linked->getEntryPointCode(stageIndex, 0, code.writeRef(), codeDiagnostics.writeRef())))
						{
							AddSlangDiagnostics(codeDiagnostics);
                            AddDiagnostic(String::Format(SE_TEXT("Failed to emit target code for entry point: {0}") ,baselineProgram.Stages[stageIndex].EntryPoint));
							return failedCompilation();
						}
						if (code == nullptr || code->getBufferPointer() == nullptr || code->getBufferSize() == 0)
						{
							AddDiagnostic(String::Format(SE_TEXT("Slang returned empty target code for entry point: {0}"), baselineProgram.Stages[stageIndex].EntryPoint));
							return failedCompilation();
						}

						ShaderStageRecord stageRecord;
						stageRecord.Stage = baselineProgram.Stages[stageIndex].Stage;
						stageRecord.EntryPoint = baselineProgram.Stages[stageIndex].EntryPoint;
						// 顶点逻辑签名来自当前 linked Program，运行时不需要重新加载 Slang 或反射 SPIR-V。
						if (stageRecord.Stage == ShaderStage::Vertex &&
						    !VertexInputCompiler::ReadVertexInputSignature(layout, stageIndex, stageRecord.VertexInputSignature, error))
						{
							AddDiagnostic(baselineProgram.ProgramId + SE_TEXT(": ") + error);
							return failedCompilation();
						}
						if (stageRecord.Stage == ShaderStage::Vertex)
						{
							if (!hasProgramVertexSignature)
							{
								programVertexSignature = stageRecord.VertexInputSignature;
								hasProgramVertexSignature = true;
							}
							else if (!VertexInputCompiler::SameVertexInputSignature(
									programVertexSignature, stageRecord.VertexInputSignature, false))
							{
								AddDiagnostic(baselineProgram.ProgramId + SE_TEXT(": vertex input semantic/type changed between variants or targets."));
								return failedCompilation();
							}
							if (!hasTargetVertexSignature)
							{
								targetVertexSignature = stageRecord.VertexInputSignature;
								hasTargetVertexSignature = true;
							}
							else if (!VertexInputCompiler::SameVertexInputSignature(
									targetVertexSignature, stageRecord.VertexInputSignature, true))
							{
								AddDiagnostic(baselineProgram.ProgramId + SE_TEXT(": vertex input locations changed between variants of one target."));
								return failedCompilation();
							}
						}
						if (!ReadOutputControlPoints(globalSession, layout, stageIndex, baselineProgram.Stages[stageIndex], stageRecord.OutputControlPoints, error))
						{
							AddDiagnostic(error);
							return failedCompilation();
						}
						stageRecord.Code.Set((const byte*)code->getBufferPointer(), (int32)code->getBufferSize());
						variantRecord.Stages.Add(stageRecord);
					}

					targetRecord.Variants.Add(variantRecord);
				}

				programRecord.Targets.Add(targetRecord);
			}

			artifact.Programs.Add(programRecord);
        }


        Sorting::QuickSort(artifact.Programs, [](const ShaderProgramRecord& a, const ShaderProgramRecord& b) {
			return a.ProgramId < b.ProgramId;
		});

		if (!ShaderArtifactWriter::WriteDeterministic(artifact, result.ShaderData, error))
		{
			AddDiagnostic(error);
			result.ShaderData.Clear();
			return failedCompilation();
		}

		if (!ShaderArtifactReader::ReadAndValidate(result.ShaderData, error))
		{
			AddDiagnostic(error);
			result.ShaderData.Clear();
			return failedCompilation();
		}

        result.SourceDependencies    = fileSystem->GetLoadedFiles();
        if (!request.SourcePath.IsEmpty())
        {
			String mainSource = FileSystem::ConvertRelativePathToAbsolute(EngineContext::StartupFolder, request.SourcePath);
			FileSystem::PathRemoveRelativeParts(mainSource);
            if (FileSystem::FileExists(mainSource) && !result.SourceDependencies.Contains(mainSource))
            {
                result.SourceDependencies.Add(mainSource);
            }
        }
	    result.MaterialInfo = materialInfo;
        result.Success        = true;
        result.CompileMessage = m_Diagnostics;
		return result;
	}

    bool SlangShaderCompiler::CreateSession(slang::IGlobalSession* globalSession,
            SlangShaderFileSystem& fileSystem,
            const ShaderProfile profile,
            const ShaderVariantPlan& variant,
		    Slang::ComPtr<slang::ISession>& session,
		    String& error)
	{
	    List<StringAnsi> macroNames;
	    List<slang::PreprocessorMacroDesc> macroDescs;
	    macroNames.SetCapacity(variant.Defines.Count(), false);
	    macroDescs.SetCapacity(variant.Defines.Count(), false);
	    for (int32 i = 0; i < variant.Defines.Count(); i++)
	    {
	        macroNames.Add(StringAnsi(variant.Defines[i]));
	    }

	    for (int32 i = 0; i < macroNames.Count(); i++)
	    {
	        slang::PreprocessorMacroDesc desc = {};
	        desc.name = macroNames[i].Get();
	        desc.value = "1";
	        macroDescs.Add(desc);
	    }

	    slang::TargetDesc targetDesc = {};
	    targetDesc.format = SLANG_SPIRV;
	    targetDesc.profile = globalSession->findProfile(GetProfileName(profile));

	    List<slang::CompilerOptionEntry> compilerOptionEntries;
	    slang::CompilerOptionEntry useVulkanEntryPointNameOption = {};
	    useVulkanEntryPointNameOption.name = slang::CompilerOptionName::VulkanUseEntryPointName;
	    useVulkanEntryPointNameOption.value.kind = slang::CompilerOptionValueKind::Int;
	    useVulkanEntryPointNameOption.value.intValue0 = 1;

	    compilerOptionEntries.Add(useVulkanEntryPointNameOption);

	    slang::CompilerOptionEntry vulkanInvertYOption = {};
	    vulkanInvertYOption.name                       = slang::CompilerOptionName::VulkanInvertY;
	    vulkanInvertYOption.value.kind                 = slang::CompilerOptionValueKind::Int;
	    vulkanInvertYOption.value.intValue0            = 1;

	    compilerOptionEntries.Add(vulkanInvertYOption);

	    slang::SessionDesc sessionDesc = {};
	    sessionDesc.targetCount = 1;
	    sessionDesc.targets = &targetDesc;
	    sessionDesc.preprocessorMacroCount = (SlangInt)macroDescs.Count();
	    sessionDesc.preprocessorMacros = macroDescs.Count() == 0 ? nullptr : macroDescs.Get();
	    sessionDesc.fileSystem = fileSystem.GetSlangFileSystem();
	    sessionDesc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_ROW_MAJOR;
	    sessionDesc.compilerOptionEntries = compilerOptionEntries.Get();
	    sessionDesc.compilerOptionEntryCount = compilerOptionEntries.Count();

	    if (!SLANG_SUCCEEDED(globalSession->createSession(sessionDesc, session.writeRef())))
	    {
	        error = SE_TEXT("Failed to create Slang session.");
	        return false;
	    }
	    return true;
	}

    List<String>& SlangShaderCompiler::GetRootFilesPath()
	{
	    static List<String> rootFiles = {
                EngineContext::StartupFolder
            };

	    return rootFiles;
	}

}
