#include "GPUShader.h"

#include "ShaderProgramInstance.h"
#include "GPUShaderProgram.h"
#include "Runtime/Core/Memory/Memory.h"

#include "Runtime/Graphics/GPUDevice.h"
#include "Runtime/ShaderCompilation/Slang/Artifact/ShaderArtifactReader.h"
#include "Runtime/ShaderCompilation/Slang/ShaderVariantPlanner.h"

namespace SE
{
	GPUShader::GPUShader() : GPUResource(SpawnParams(UID::New(), TypeInitializer))
	{
	}

	GPUShader::~GPUShader()
	{
		ReleasePrograms();
	}

    bool GPUShader::HasProgram(const String& programName) const
    {
        for (const ShaderProgramRecord& program : m_Artifact.Programs)
        {
            if (program.ProgramId == programName)
                return true;
        }
        return false;
    }

    bool GPUShader::IsGraphicsProgram(const String& programName, const ShaderVariants& variants) const
    {
        const ShaderProgramRecord* program;
        const ShaderTargetRecord*  target;
        const ShaderVariantRecord* variant;
        if (!SelectProgram(programName, variants, program, target, variant))
        {
            return false;
        }

        bool hasVertex = false;
        for (const ShaderStageRecord& stage : variant->Stages)
        {
            if (stage.Stage == ShaderStage::Compute)
            {
                return false;
            }
            hasVertex |= stage.Stage == ShaderStage::Vertex;
        }
        return hasVertex;
    }

    bool GPUShader::Load(const byte* data, int dataLength)
    {
        ShaderArtifact artifact;
        String       error;
        if (!ShaderArtifactReader::Read(data, dataLength, artifact, error))
		{
            LOG_ERROR("Graphics", "{0} Failed to read ShaderArtifact artifact: {1}", GetName(), error);
			return false;
		}
		ReleasePrograms();
		m_Artifact = MoveTemp(artifact);
		int32 programCapacity = 0;
		for (int32 programIndex = 0; programIndex < m_Artifact.Programs.Count(); programIndex++)
		{
			for (int32 targetIndex = 0; targetIndex < m_Artifact.Programs[programIndex].Targets.Count(); targetIndex++)
			{
				programCapacity += m_Artifact.Programs[programIndex].Targets[targetIndex].Variants.Count();
			}
		}
		m_Programs.SetCapacity(programCapacity, false);
        m_MemoryUsage = dataLength;
		return true;
    }

    bool GPUShader::SelectProgram(const String&             programName,
                                      const ShaderVariants&       defines,
                                      const ShaderProgramRecord*& program,
                                      const ShaderTargetRecord*&  target,
                                      const ShaderVariantRecord*& variant) const
    {
	    program = nullptr;
	    target = nullptr;
	    variant = nullptr;

	    for (int32 index = 0; index < m_Artifact.Programs.Count(); index++)
	    {
	        if (m_Artifact.Programs[index].ProgramId == programName)
	        {
	            program = &m_Artifact.Programs[index];
	            break;
	        }
	    }

	    if (program == nullptr)
	    {
	        LOG_ERROR("Graphics", "{0} ProgramId {1} was not found.", GetName(), programName);
	        return false;
	    }

	    ShaderProfile targetKey = GPUDevice::instance->GetShaderProfile();

	    for (int32 index = 0; index < program->Targets.Count(); index++)
	    {
	        if (program->Targets[index].Target == targetKey)
	        {
	            target = &program->Targets[index];
	            break;
	        }
	    }

	    if (target == nullptr)
	    {
	        LOG_ERROR("Graphics", "{0} exact target was not found.", GetName());
	        return false;
	    }

	    ShaderVariantPlan normalized;
	    String error;
        if (!ShaderVariantPlanner::Normalize(program->VariantGroups, defines, normalized, error, true))
        {
	        LOG_ERROR("Graphics", "{0} Failed to normalize shader variant: {1}", GetName(), error);
	        return false;
	    }

	    // 运行时输入的 Defines 不直接比较字符串，而是先归一化到编译端同一套 Variant key。
	    for (int32 index = 0; index < target->Variants.Count(); index++)
	    {
	        if (target->Variants[index].VariantID == normalized.VariantID)
	        {
	            variant = &target->Variants[index];
	            break;
	        }
	    }

	    if (variant == nullptr)
	    {
	        LOG_ERROR("Graphics", "{0} ShaderArtifact requested variant was not compiled.", GetName());
	        return false;
	    }

	    return true;
	}

	bool GPUShader::CreateProgram(const ShaderProgramRecord* program, const ShaderTargetRecord* target, const ShaderVariantRecord* variant, GPUShaderProgram*& shaderProgram)
	{
		// Variant 记录来自 _artifact，指针在下一次 Load/Release 前稳定，可作为当前 GPUShader 内部缓存 key。
		for (int32 index = 0; index < m_Programs.Count(); index++)
		{
			if (m_Programs[index]->GetVariant() == variant)
			{
				shaderProgram = m_Programs[index];
				return true;
			}
		}

		GPUShaderProgram* created = CreateShaderProgram(program, target, variant);
		if (created == nullptr)
		{
			return false;
		}

		m_Programs.Add(created);
		shaderProgram = created;
		return true;
	}

	bool GPUShader::GetOrCreateProgram(const String& programName, const ShaderVariants& variants, GPUShaderProgram*& program)
	{
		const ShaderProgramRecord* programRecord;
		const ShaderTargetRecord* target;
		const ShaderVariantRecord* variant;
        if (!SelectProgram(programName, variants, programRecord, target, variant))
		{
			return false;
		}

		GPUShaderProgram* shaderProgram = nullptr;
        if (!CreateProgram(programRecord, target, variant, shaderProgram))
		{
			return false;
		}

		program = shaderProgram;

		return true;
	}

    bool GPUShader::GetOrCreateProgram(const String& programName, GPUShaderProgram*& program)
    {
        return GetOrCreateProgram(programName, ShaderVariants(), program);
    }

    void GPUShader::ReleasePrograms()
	{
		m_Programs.ClearDelete();
	}

	GPUResourceType GPUShader::GetResType() const
	{
		return GPUResourceType::Shader;
	}

	void GPUShader::OnReleaseGPU()
	{
		ReleasePrograms();
		m_MemoryUsage = 0;
	}
}
