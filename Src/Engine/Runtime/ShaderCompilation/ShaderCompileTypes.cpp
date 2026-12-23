#include "ShaderCompileTypes.h"

#include "Runtime/Core/Types/Collections/Sorting.h"

namespace SE
{
    uint32 MaterialParameterDeclaration::GetValueSize() const
    {
        switch (Type)
        {
            case ShaderParameterType::Bool:
            case ShaderParameterType::Integer:
            case ShaderParameterType::Enum:
            case ShaderParameterType::Float:
                return 4;
            case ShaderParameterType::Vector2:
                return 8;
            case ShaderParameterType::Vector3:
                return 12;
            case ShaderParameterType::Vector4:
            case ShaderParameterType::Color:
                return 16;
            case ShaderParameterType::Matrix:
                return 64;
            default:
                return 0;
        }
    }

    void ShaderVariants::Add(const ShaderVariant& variant)
    {
        m_VariantList.Add(variant);
    }

    void ShaderVariants::Add(String& name, String& value)
    {
        m_VariantList.Add(ShaderVariant(name, value));
    }

    void ShaderVariants::Push(const ShaderVariant& variant)
    {
        m_VariantList.Push(variant);
    }

    void ShaderVariants::Push(const ShaderVariants& variants)
    {
        m_VariantList.Add(variants.m_VariantList);
    }

    void ShaderVariants::Push(const String& name, const String& value)
    {
        m_VariantList.Push(ShaderVariant(name, value));
    }

    void ShaderVariants::Pop()
    {
        m_VariantList.RemoveLast();
    }

    void ShaderVariants::Pop(int count)
    {
        m_VariantList.RemoveAt(m_VariantList.Count() - count, count);
    }

    int ShaderVariants::Count() const
    {
        return m_VariantList.Count();
    }

    void ShaderVariants::Clear()
    {
        m_VariantList.Clear();
    }

    StringID ShaderVariants::ToStringID()
    {
        Sorting::QuickSort(m_VariantList, [](const ShaderVariant& variant1, const ShaderVariant& variant2) {
            return variant1.name < variant2.name;
        });

        StringBuilder builder;
        int count = m_VariantList.Count();
        for (int i = 0; i < count; ++i)
        {
            ShaderVariant& v = m_VariantList[i];

            builder.Append(v.name);
            builder.Append(SE_TEXT("="));
            builder.Append(v.value);

            if (count > 1 && i < count)
            {
                builder.Append(SE_TEXT(","));
            }
        }

        return StringID(builder.ToString());
    }
}
