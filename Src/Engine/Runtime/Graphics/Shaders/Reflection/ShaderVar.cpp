#include "ShaderVar.h"

#include "../ShaderProgramInstance.h"
#include "ShaderNameResolver.h"

namespace SE
{
    bool ShaderVar::FindMember(const String& name, ShaderVar& result) const
    {
        if (!IsValid())
        {
            LOG_ERROR("Graphics", "Shader variable is not valid.");
            result = ShaderVar();
            return false;
        }
        ShaderVarLocation location;
        String msg;
        if (!ShaderNameResolver::ResolveMember(*m_Reflection, m_Location, name, location, msg))
        {
            LOG_ERROR("Graphics", "Shader variable resolve failed {0}.", msg);
            return false;
        }
        result = ShaderVar(m_Instance, m_Reflection, location);
        return true;
    }

    bool ShaderVar::GetElement(const uint32 index, ShaderVar& result) const
    {
        if (!IsValid())
        {
            LOG_ERROR("Graphics", "Shader variable is not valid.");
            result = ShaderVar();
            return false;
        }
        ShaderVarLocation location;
        String msg;
        if (!ShaderNameResolver::ResolveIndex(*m_Reflection, m_Location, index, location, msg))
        {
            LOG_ERROR("Graphics", "Shader variable resolve failed {0}.", msg);
            return false;
        }
        result = ShaderVar(m_Instance, m_Reflection, location);
        return true;
    }

    ShaderVar ShaderVar::operator[](const uint32 index) const
    {
        ShaderVar result;
        GetElement(index, result);
        return result;
    }

    void ShaderVar::SetTexture(GPUTextureView* value) const
    {
        if (!IsValid())
        {
            LOG_ERROR("Graphics", "Shader variable is not valid.");
            return;
        }
        m_Instance->SetTexture(m_Location, value);
    }

    void ShaderVar::SetBuffer(GPUBuffer* value) const
    {
        if (!IsValid())
        {
            LOG_ERROR("Graphics", "Shader variable is not valid.");
            return;
        }
        m_Instance->SetBuffer(m_Location, value);
    }

    void ShaderVar::SetSampler(GPUSampler* value) const
    {
        if (!IsValid())
        {
            LOG_ERROR("Graphics", "Shader variable is not valid.");
            return;
        }
        m_Instance->SetSampler(m_Location, value);
    }

    void ShaderVar::SetUniform(const void* data, const uint32 size) const
    {
        if (!IsValid())
        {
            LOG_ERROR("Graphics", "Shader variable is not valid.");
            return;
        }
        m_Instance->SetUniform(m_Location, data, size);
    }
} // namespace SE
