#pragma once

#if SE_EDITOR
#include "Runtime/Level/ActorGizmos.h"
#include <Runtime/Graphics/Base/GPUPipelineState.h>
#include <Runtime/Graphics/Base/VertexFactoryLayout.h>
#include <Runtime/Graphics/Viewport.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RendererPass.h>
#include <Runtime/Resource/AssetRef.h>

namespace SE
{
    class Actor;
    class GPUBuffer;
    class GPUTextureView;
    class Shader;
    class ShaderProgramInstance;

    class GizmosPass final : public RendererPass<GizmosPass>
    {
    public:
        String ToString() const override { return SE_TEXT("Actor Gizmos"); }
        bool Init() override;
        void Dispose() override;
        // Render thread only. The task owns the output, the pass owns the reusable vertex buffer.
        void Render(RenderContext& context, GPUTextureView* pOutput, const Viewport& viewport);

    private:
        AssetRef<Shader>       m_Shader;
        VertexFactoryLayout    m_Layout;
        GPUPipelineState*      m_Pipeline = nullptr;
        ShaderProgramInstance* m_Program = nullptr;
        GPUBuffer*             m_VertexBuffer = nullptr;

        bool SetupResources() override;
        void OnShaderReloading(Asset* pAsset);
        void CollectActor(RenderContext& Context, ActorDebugDraw& Draw, Actor* pActor);
    };
} // namespace SE
#endif
