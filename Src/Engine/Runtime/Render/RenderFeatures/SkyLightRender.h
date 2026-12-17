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

        /// Bind this view's specular inputs on the render thread. Null SSR leaves only the sky term.
        void BindReflections(RenderContext& context, ShaderProgramInstance& program, GPUTextureView* pSSR) const;

        /// Borrowed on the render thread until the next shader reload. Null before integration.
        GPUTextureView* GetPreIntegratedGF() const;

    private:
        enum Program { PrepareSource, DownsampleFace, ProjectDiffuse, FilterSpecular, IntegrateGF, ApplyDiffuse, ApplySpecular, ProgramCount };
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
