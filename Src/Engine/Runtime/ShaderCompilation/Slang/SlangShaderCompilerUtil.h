#pragma once
#include <slang.h>
#include <Runtime/Core/Types/Variable.h>
#include <Runtime/Graphics/Base/GPUEnums.h>

namespace SE
{
    class ShaderMacroGroup;
    struct ShaderProgramDeclaration;
    struct ShaderProgramStageDeclaration;

    class SlangShaderCompilerUtil
    {
    public:
        static bool ReadAttributeInt(slang::Attribute* attribute, const uint32 argumentIndex, int32& value);

        static bool ReadAttributeString(slang::Attribute* attribute, const uint32 argumentIndex, String& value);

        static bool IsAttribute(slang::Attribute* attribute, const char* name);

        static bool HasAttribute(slang::TypeReflection* type, const char* name);

        static SlangStage ToSlangStage(const ShaderStage stage);

        static bool GetPackedValueSize(slang::TypeReflection* pType, uint32& size);

        static bool ReadOutputControlPoints(slang::IGlobalSession* globalSession,
                                            slang::ProgramLayout* layout,
                                            const int32 entryPointIndex,
                                            const ShaderProgramStageDeclaration& stage,
                                            int32& outputControlPoints,
                                            String& error);

        static const char* GetProfileName(const ShaderProfile profile);

        static void SplitMacroGroup(const StringAnsi& raw, ShaderMacroGroup& group);

        static bool HasStage(const ShaderProgramDeclaration& program, const ShaderStage stage);

        static bool SameProgramShape(const ShaderProgramDeclaration& a, const ShaderProgramDeclaration& b);

        static ShaderProgramDeclaration* FindProgram(List<ShaderProgramDeclaration>& programs, const String& programId);
    };
}
