#pragma once

#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    class GPUTexture;
    class GPUTextureView;
    class GPUPipelineState;
    struct RenderContext;

    // The renderer owns the programs. Each render task owns its environment textures.
    class SkyLightRender
    {
    public:
        ~SkyLightRender();
        void UpdateEnvironment(RenderContext& context);
        void Render(RenderContext& context, GPUTexture* lightBuffer);

    private:
        enum Program { PrepareSource, DownsampleFace, ProjectDiffuse, FilterSpecular, IntegrateGF, ApplyEnvironment, ProgramCount };
        bool PrepareSourceMips(RenderContext& context, GPUTextureView* pInput);

        bool SetupResources();
        void OnShaderReloading(Asset* asset);

        AssetRef<Shader> m_Shader;
        ShaderProgramInstance* m_Programs[ProgramCount] = {};
        GPUPipelineState* m_Pipelines[ProgramCount] = {};
        uint64 m_ShaderVersion = 1;
        GPUTexture* m_PreIntegratedGF = nullptr;
    };
}
