#include <Runtime/ShaderCompilation/Slang/ShaderVariantPlanner.h>

#include "Runtime/Core/Types/Collections/ListExtensions.h"
#include "Runtime/Core/Types/Collections/Sorting.h"
#include "Runtime/ShaderCompilation/ShaderCompileTypes.h"

namespace SE
{
    bool ShaderVariantPlanner::ContainsDefine(const List<String>& defines, const String& value)
    {
        for (int32 i = 0; i < defines.Count(); i++)
        {
            if (defines[i] == value)
            {
                return true;
            }
        }
        return false;
    }

    bool ShaderVariantPlanner::ValidateGroups(const List<ShaderMacroGroup>& groups, String& error)
    {
        for (int32 groupIndex = 0; groupIndex < groups.Count(); groupIndex++)
        {
            const ShaderMacroGroup& group = groups[groupIndex];
            if (group.Name.IsEmpty() || group.Members.IsEmpty())
            {
                error = SE_TEXT("Shader macro group requires a name and at least one member.");
                return false;
            }
            for (int32 previous = 0; previous < groupIndex; previous++)
            {
                if (groups[previous].Name == group.Name)
                {
                    error = SE_TEXT("Duplicate shader macro group: ") + group.Name;
                    return false;
                }
            }
            // Separators and whitespace cannot be represented in name=member variant keys.
            for (int32 tokenIndex = -1; tokenIndex < group.Members.Count(); tokenIndex++)
            {
                const String& token = tokenIndex == -1 ? group.Name : group.Members[tokenIndex];
                if (token.IsEmpty())
                {
                    error = SE_TEXT("Empty shader macro group member: ") + group.Name;
                    return false;
                }
                for (int32 index = 0; index < token.Length(); index++)
                {
                    if (token[index] == SE_TEXT('=') || token[index] == SE_TEXT(';') || token[index] == SE_TEXT(',') || StringUtils::IsWhitespace(token[index]))
                    {
                        error = SE_TEXT("Invalid shader macro group name or member: ") + token;
                        return false;
                    }
                }
                for (int32 previous = 0; previous < tokenIndex; previous++)
                {
                    if (group.Members[previous] == token)
                    {
                        error = SE_TEXT("Duplicate shader macro group member: ") + group.Name + SE_TEXT("=") + token;
                        return false;
                    }
                }
            }
            if (group.DefaultMember != group.Members[0])
            {
                error = SE_TEXT("Shader macro group default must be its first member: ") + group.Name;
                return false;
            }
        }
        return true;
    }

    bool ShaderVariantPlanner::BuildCartesian(const List<ShaderMacroGroup>& groups, const int32 groupIndex, ShaderVariants& currentVariants, List<ShaderVariantPlan>& variants, String& error)
    {
        if (groupIndex == groups.Count())
        {
            ShaderVariantPlan plan;
            if (!Normalize(groups, currentVariants, plan, error, false))
            {
                return false;
            }
            variants.Add(plan);
            return true;
        }

        const ShaderMacroGroup& group = groups[groupIndex];
        for (int32 i = 0; i < group.Members.Count(); i++)
        {
            currentVariants.Push(ShaderVariant(group.Name, group.Members[i]));
            const bool success = BuildCartesian(groups, groupIndex + 1, currentVariants, variants, error);
            currentVariants.Pop();
            if (!success)
            {
                return false;
            }
        }
        return true;
    }

    bool ShaderVariantPlanner::BuildAll(const List<ShaderMacroGroup>& groups, List<ShaderVariantPlan>& variantPlans, String& error)
    {
        variantPlans.Clear();
        if (!ValidateGroups(groups, error))
        {
            return false;
        }

        ShaderVariants variants;
        return BuildCartesian(groups, 0, variants, variantPlans, error);
    }

    bool ShaderVariantPlanner::Normalize(const List<ShaderMacroGroup>& groups, const ShaderVariants& variants, ShaderVariantPlan& variant, String& error, const bool ignoreUndeclaredGroups)
    {
        variant.Defines.Clear();
        variant.VariantID = StringID::Invalid;
        if (!ValidateGroups(groups, error))
        {
            return false;
        }

        List<String> selectedMembers;
        selectedMembers.Resize(groups.Count());
        for (int32 selectionIndex = 0; selectionIndex < variants.Count(); selectionIndex++)
        {
            const ShaderVariant& selection = variants[selectionIndex];
            int32 groupIndex = -1;
            for (int32 index = 0; index < groups.Count(); index++)
            {
                if (groups[index].Name == selection.name)
                {
                    groupIndex = index;
                    break;
                }
            }

            if (groupIndex == -1)
            {
                if (ignoreUndeclaredGroups)
                {
                    continue;
                }
                error = SE_TEXT("Undeclared shader macro group: ") + selection.name;
                return false;
            }

            if (!ContainsDefine(groups[groupIndex].Members, selection.value))
            {
                error = SE_TEXT("Invalid shader macro group member: ") + selection.value;
                return false;
            }

            if (!selectedMembers[groupIndex].IsEmpty() && selectedMembers[groupIndex] != selection.value)
            {
                error = SE_TEXT("Conflicting shader macro group selections: ") + selection.name;
                return false;
            }
            selectedMembers[groupIndex] = selection.value;
        }

        ShaderVariants normalized;
        for (int32 groupIndex = 0; groupIndex < groups.Count(); groupIndex++)
        {
            const ShaderMacroGroup& group    = groups[groupIndex];
            const String&           selected = selectedMembers[groupIndex].IsEmpty() ? group.Members[0] : selectedMembers[groupIndex];

            normalized.Add(ShaderVariant(group.Name, selected));

            // Group names identify variants; Slang still receives only the selected member macros.
            if (selected != SE_TEXT("_") && !ContainsDefine(variant.Defines, selected))
            {
                variant.Defines.Add(selected);
            }
        }

        variant.VariantID = normalized.ToStringID();
        return true;
    }
}
