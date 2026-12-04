#pragma once

#include "Runtime/API.h"
#include "Runtime/Core/Types/Collections/List.h"
#include "Runtime/Core/Types/Strings/String.h"
#include "Runtime/Core/Types/Strings/StringID.h"

namespace SE
{
    struct ShaderVariants;

    struct SE_API_RUNTIME ShaderMacroGroup
	{
        String       Name;
        List<String> Members;
        String       DefaultMember;
	};

	struct SE_API_RUNTIME ShaderVariantPlan
	{
		List<String> Defines;
        StringID   VariantID;
	};

	class SE_API_RUNTIME ShaderVariantPlanner
	{
	public:
        // Reject invalid declarations, including defaults that differ from the first member.
        static bool ValidateGroups(const List<ShaderMacroGroup>& groups, String& error);
        static bool BuildAll(const List<ShaderMacroGroup>& groups, List<ShaderVariantPlan>& variants, String& error);
        // Requests use name=member. Only runtime selection may ignore undeclared groups; malformed requests always fail.
        static bool Normalize(const List<ShaderMacroGroup>& groups, const ShaderVariants& variants, ShaderVariantPlan& variant, String& error, bool ignoreUndeclaredGroups);

    private:
		static bool ContainsDefine(const List<String>& defines, const String& value);
        static bool BuildCartesian(const List<ShaderMacroGroup>& groups, int32 groupIndex, ShaderVariants& currentVariants, List<ShaderVariantPlan>& variants, String& error);
    };
}
