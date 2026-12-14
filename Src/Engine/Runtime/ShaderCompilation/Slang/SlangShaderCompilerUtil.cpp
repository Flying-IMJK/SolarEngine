#include "SlangShaderCompilerUtil.h"
#include <Runtime/Core/Logging/Logging.h>
#include <Runtime/Core/Types/Strings/String.h>
#include <Runtime/ShaderCompilation/Slang/Artifact/ShaderArtifact.h>

namespace SE
{
    bool SlangShaderCompilerUtil::ReadAttributeInt(slang::Attribute* attribute, const uint32 argumentIndex, int32& value)
    {
        int slangValue = 0;
        if (!SLANG_SUCCEEDED(attribute->getArgumentValueInt(argumentIndex, &slangValue)))
        {
            return false;
        }
        value = static_cast<int32>(slangValue);
        return true;
    }

    bool SlangShaderCompilerUtil::ReadAttributeString(slang::Attribute* attribute, const uint32 argumentIndex, String& value)
    {
        size_t      length = 0;
        const char* text   = attribute->getArgumentValueString(argumentIndex, &length);
        if (text == nullptr)
        {
            return false;
        }
        value.SetUTF8(text, static_cast<int32>(length));
        return true;
    }

    bool SlangShaderCompilerUtil::IsAttribute(slang::Attribute* attribute, const char* name)
    {
        if (attribute == nullptr)
        {
            return false;
        }
        const char* attributeName = attribute->getName();
        if (attributeName == nullptr)
        {
            return false;
        }
        const StringAnsiView actual   = StringAnsiView(attributeName);
        const StringAnsiView expected = StringAnsiView(name);
        const StringAnsi     expected2 = StringAnsi(name) + StringAnsi(SE_TEXT("Attribute"));
        return actual == expected || actual == expected2;
    }

    bool SlangShaderCompilerUtil::HasAttribute(slang::TypeReflection* type, const char* name)
    {
        if (type == nullptr)
        {
            return false;
        }
        for (unsigned int i = 0; i < type->getUserAttributeCount(); i++)
        {
            if (IsAttribute(type->getUserAttributeByIndex(i), name))
            {
                return true;
            }
        }
        return false;
    }

    SlangStage SlangShaderCompilerUtil::ToSlangStage(const ShaderStage stage)
    {
        switch (stage)
        {
            case ShaderStage::Vertex:
                return SLANG_STAGE_VERTEX;
            case ShaderStage::Hull:
                return SLANG_STAGE_HULL;
            case ShaderStage::Domain:
                return SLANG_STAGE_DOMAIN;
            case ShaderStage::Geometry:
                return SLANG_STAGE_GEOMETRY;
            case ShaderStage::Pixel:
                return SLANG_STAGE_FRAGMENT;
            case ShaderStage::Compute:
                return SLANG_STAGE_COMPUTE;
            default:
                return SLANG_STAGE_NONE;
        }
    }

    bool SlangShaderCompilerUtil::GetPackedValueSize(slang::TypeReflection* pType, uint32& size)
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
        if (kind == slang::TypeReflection::Kind::Enum)
        {
            // Struct initializers store each enum using its underlying integer width.
            slang::TypeReflection* underlying = pType->getElementType();
            if (!underlying)
            {
                return false;
            }
            switch (underlying->getScalarType())
            {
                case slang::TypeReflection::ScalarType::Int8:
                case slang::TypeReflection::ScalarType::UInt8:
                    size = 1;
                    return true;
                case slang::TypeReflection::ScalarType::Int16:
                case slang::TypeReflection::ScalarType::UInt16:
                    size = 2;
                    return true;
                case slang::TypeReflection::ScalarType::Int32:
                case slang::TypeReflection::ScalarType::UInt32:
                    size = 4;
                    return true;
                case slang::TypeReflection::ScalarType::Int64:
                case slang::TypeReflection::ScalarType::UInt64:
                case slang::TypeReflection::ScalarType::IntPtr:
                case slang::TypeReflection::ScalarType::UIntPtr:
                    size = 8;
                    return true;
                default:
                    return false;
            }
        }
        const auto scalarType = pType->getScalarType();
        if (scalarType != slang::TypeReflection::ScalarType::Bool && scalarType != slang::TypeReflection::ScalarType::Int32 && scalarType != slang::TypeReflection::ScalarType::UInt32 &&
            scalarType != slang::TypeReflection::ScalarType::Float32)
            return false;
        size = 4;
        if (kind == slang::TypeReflection::Kind::Vector)
            size *= static_cast<uint32>(pType->getElementCount());
        else if (kind == slang::TypeReflection::Kind::Matrix)
            size *= pType->getRowCount() * pType->getColumnCount();
        else if (kind != slang::TypeReflection::Kind::Scalar)
            return false;
        return true;
    }

    bool SlangShaderCompilerUtil::ReadOutputControlPoints(slang::IGlobalSession* globalSession,
                                                          slang::ProgramLayout* layout,
                                                          const int32 entryPointIndex,
                                                          const ShaderProgramStageDeclaration& stage,
                                                          int32& outputControlPoints,
                                                          String& error)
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

    const char* SlangShaderCompilerUtil::GetProfileName(const ShaderProfile profile)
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

    void SlangShaderCompilerUtil::SplitMacroGroup(const StringAnsi& raw, ShaderMacroGroup& group)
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
        if (group.Members.Count() > 0)
        {
            group.DefaultMember = group.Members[0];
        }
        else
        {
            group.DefaultMember = String::Empty;
        }
    }

    bool SlangShaderCompilerUtil::HasStage(const ShaderProgramDeclaration& program, const ShaderStage stage)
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

    bool SlangShaderCompilerUtil::SameProgramShape(const ShaderProgramDeclaration& a, const ShaderProgramDeclaration& b)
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

    ShaderProgramDeclaration* SlangShaderCompilerUtil::FindProgram(List<ShaderProgramDeclaration>& programs, const String& programId)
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
}
