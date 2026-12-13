#pragma once

#include <Runtime/Core/Types/Collections/List.h>
#include <Runtime/Graphics/Base/GPUPipelineState.h>
#include <Runtime/Render/Assets/Material/IMaterial.h>
#include <Runtime/ShaderCompilation/ShaderCompileTypes.h>

namespace SE
{
#define MATERIAL_GRAPH_VERSION 1

    class MemoryReadStream;
    class GPUShader;
    class GPUShaderProgram;

    /// Owns its GPUShader, render-thread Program instances, and pipelines.
    class MaterialShader : public IMaterial
    {
    protected:
        MaterialInfo m_Info;
        ShaderProgramInstance* m_SelectedProgram = nullptr;

        bool BindProgram(BindParameters& params, const String& programName, const GPUPipelineState::Description& description);
        GPUPipelineState::Description GetSurfacePipelineDescription(const BindParameters& params) const;
        bool HasProgram(const String& programName) const;

    public:
        ~MaterialShader() override;

        ShaderProgramInstance* GetProgram() override;

        const MaterialInfo& GetInfo() const override;
        GPUShader* GetShader() const override;
        bool IsReady() const override;
        virtual void Unload();

        /// Changes selection without releasing cached render resources. Synchronize with Bind on the owning material.
        void SetVariants(const ShaderVariants& variants);

        static MaterialShader* Create(const StringView& name, MemoryReadStream& shaderCacheStream, const MaterialInfo& info);
        static MaterialShader* CreateDummy(MemoryReadStream& shaderCacheStream, const MaterialInfo& info);

    private:
        struct ProgramState
        {
            String                      Name;
            bool                        Instanced = false;
            List<String>                VariantMembers;
            GPUShaderProgram*           Program   = nullptr;
            ShaderProgramInstance*      Instance  = nullptr;

            GPUPipelineState::Description Description;
            GPUPipelineState*             Pipeline = nullptr;
        };

        static MaterialShader* Create(const MaterialInfo& info);

        bool                m_IsLoaded = false;
        GPUShader*          m_Shader   = nullptr;
        List<ProgramState>  m_Programs;
        ShaderVariants      m_Variants;
    };
} // namespace SE
