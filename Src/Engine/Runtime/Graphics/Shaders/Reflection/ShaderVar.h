#pragma once

#include "Runtime/API.h"
#include "Runtime/Core/Types/Strings/String.h"

namespace SE
{
    class GPUBuffer;
    class GPUSampler;
    class GPUTextureView;
    class GPUTexture;
    class ShaderProgramInstance;
    class ShaderProgramReflection;

    enum class ShaderParameterAddressKind : byte
    {
        Invalid,
        UniformValue,
        UniformBlock,
        Resource,
    };

    // NamePath 在反射树中的定位结果。预计算索引用于 Instance 热路径；
    // Uniform offsets and logical slots are valid only for the immutable Reflection that produced them.
    struct SE_API_RUNTIME ShaderVarLocation
    {
        ShaderParameterAddressKind Kind                     = ShaderParameterAddressKind::Invalid;
        uint32                     BlockId                  = 0;
        int32                      UniformBlockIndex        = -1;
        int32                      UniformByteOffset        = -1;
        uint32                     UniformByteSize          = 0;
        int32                      LogicalResourceSlotIndex = -1;
        int32                      ResourceRangeIndex       = -1;
        int32                      ResourceIndex            = -1;
        uint32                     TypeId                   = 0;
    };

    // 面向上层的shader参数访问对象，不缓存跨 Setter 调用的 NamePath 地址。
    // 它不持有数据
    class SE_API_RUNTIME ShaderVar
    {
    public:
        ShaderVar() = default;
        ShaderVar(ShaderProgramInstance*         instance,
                  const ShaderProgramReflection* reflection,
                  const ShaderVarLocation&       location) :
            m_Instance(instance), m_Reflection(reflection), m_Location(location)
        {}

        bool      FindMember(const String& name, ShaderVar& result) const;
        bool      GetElement(uint32 index, ShaderVar& result) const;
        ShaderVar operator[](uint32 index) const;
        void      SetTexture(GPUTextureView* value) const;
        void      SetBuffer(GPUBuffer* value) const;
        void      SetSampler(GPUSampler* value) const;
        void      SetUniform(const void* data, uint32 size) const;

        const ShaderVarLocation& GetLocation() const { return m_Location; }

        bool IsValid() const { return m_Instance != nullptr && m_Reflection != nullptr; }

    private:
        ShaderProgramInstance*         m_Instance = nullptr;
        const ShaderProgramReflection* m_Reflection = nullptr;
        ShaderVarLocation              m_Location;
    };
} // namespace SE
