#include <Runtime/Render/RenderPass/GizmosPass.h>

#if SE_EDITOR
#include <Runtime/Graphics/Base/GPUBuffer.h>
#include <Runtime/Graphics/Base/RenderGeometry.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/Shaders/ShaderProgramInstance.h>
#include <Runtime/Graphics/Textures/GPUTexture.h>
#include <Runtime/Level/Level.h>
#include <Runtime/Level/Scene/Scene.h>
#include <Runtime/Render/RenderBuffers.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Render/RenderTask.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    bool GizmosPass::Init()
    {
        m_Shader = AssetContent::LoadAsyncInternal<Shader>(SE_TEXT("Shaders/Editor/ActorGizmos"));
        if (m_Shader.HasReference())
            m_Shader->OnReloadingEvent.Bind<GizmosPass, &GizmosPass::OnShaderReloading>(this);

        using Vertex = ActorDebugDraw::Vertex;
        const List<VertexFactoryBufferBinding> bindings = {{0, sizeof(Vertex), VertexFactoryInputRate::PerVertex, 0}};
        const List<VertexFactoryInputElement> elements = {
            {SE_TEXT("POSITION"), 0, PixelFormat::R32G32B32A32_Float, 0, OFFSET_OF(Vertex, Position)},
            {SE_TEXT("COLOR"), 0, PixelFormat::R32G32B32A32_Float, 0, OFFSET_OF(Vertex, Color)},
            {SE_TEXT("TEXCOORD"), 0, PixelFormat::R32_Float, 0, OFFSET_OF(Vertex, OccludedOpacity)}
        };
        return VertexFactoryLayout::Create(bindings, elements, m_Layout);
    }

    void GizmosPass::OnShaderReloading(Asset* pAsset)
    {
        DeleteObjectSafe(m_Pipeline);
        DeleteObjectSafe(m_Program);
        InvalidateResources();
    }

    void GizmosPass::CollectActor(RenderContext& Context, ActorDebugDraw& Draw, Actor* pActor)
    {
        if (!pActor || !pActor->IsActiveInHierarchy())
        {
            return;
        }

        if (Context.view.RenderLayersMask.HasLayer(pActor->GetLayer()))
        {
            Draw.Face = -1;
            Draw.Selection = Context.list->GizmoSelection.TryGet(pActor->GetID());
            Draw.Selected = Draw.Selection != nullptr;
            if (Draw.Selected && Draw.Selection->HasItems())
            {
                Draw.Face = Draw.Selection->First();
            }
            pActor->OnDebugDraw(Draw);
            if (Draw.Selected)
            {
                pActor->OnDebugDrawSelected(Draw);
            }
        }
        for (int32 i = 0; i < pActor->GetChildrenCount(); i++)
        {
            CollectActor(Context, Draw, pActor->GetChild(i));
        }
    }

    bool GizmosPass::SetupResources()
    {
        if (!m_Shader.HasReference() || !m_Shader->IsLoaded())
        {
            return false;
        }
        GPUShaderProgram* program = nullptr;
        if (!m_Shader->SelectProgram(SE_TEXT("ActorGizmos"), {}, program))
        {
            return false;
        }

        auto desc = GPUPipelineState::Description::DefaultNoDepth;
        desc.DepthClipEnable = true;
        desc.CullMode = CullMode::TwoSided;
        desc.BlendMode = BlendingMode::AlphaBlend;
        m_Pipeline = GPUDevice::instance->CreatePipelineState();
        m_Program = New<ShaderProgramInstance>();
        if (!m_Pipeline || !m_Program->Initialize(program) || !m_Pipeline->Init(desc, program))
        {
            DeleteObjectSafe(m_Pipeline);
            DeleteObjectSafe(m_Program);
            return false;
        }
        return true;
    }

    void GizmosPass::Dispose()
    {
        if (m_Shader.HasReference())
        {
            m_Shader->OnReloadingEvent.Unbind<GizmosPass, &GizmosPass::OnShaderReloading>(this);
        }
        DeleteObjectSafe(m_VertexBuffer);
        DeleteObjectSafe(m_Pipeline);
        DeleteObjectSafe(m_Program);
        m_Shader = nullptr;
        RendererPass::Dispose();
    }

    void GizmosPass::Render(RenderContext& context, GPUTextureView* pOutput, const Viewport& viewport)
    {
        if (viewport.Width <= 0 || viewport.Height <= 0 || CheckIfSkipPass())
        {
            return;
        }

        ActorDebugDraw draw{context, viewport};
        const auto* task = context.task;
        
        if (EnumHasAllFlags(task->ActorsSource, ActorsSources::Scenes))
        {
            for (Scene* scene : Level::Scenes)
            {
                CollectActor(context, draw, scene);
            }
        }
        if (EnumHasAllFlags(task->ActorsSource, ActorsSources::CustomScenes))
        {
            for (Scene* scene : task->CustomScenes)
            {
                CollectActor(context, draw, scene);
            }
        }
        if (EnumHasAllFlags(task->ActorsSource, ActorsSources::CustomActors))
        {
            for (RenderActor* actor : task->CustomActors)
            {
                CollectActor(context, draw, actor);
            }
        }

        const int32 count = draw.Vertices.Count();
        if (!count)
        {
            return;
        }
        if (!m_VertexBuffer)
        {
            m_VertexBuffer = GPUDevice::instance->CreateBuffer(SE_TEXT("ActorGizmos.VB"));
        }
        const uint32 stride = sizeof(ActorDebugDraw::Vertex);
        const uint32 bytes = count * stride;
        if (!m_VertexBuffer || (m_VertexBuffer->GetSize() < bytes &&
            !m_VertexBuffer->Init(GPUBufferDescription::Vertex(stride, Math::AlignUp<int32>(count, 256), GPUResourceUsage::Dynamic))))
        {
            return;
        }

        auto* gpu = context.gpuContext;
        gpu->UpdateBuffer(m_VertexBuffer, draw.Vertices.Get(), bytes);
        const Float4 mapping(context.buffers->GetWidth() / viewport.Width, context.buffers->GetHeight() / viewport.Height, viewport.X, viewport.Y);
        m_Program->SetConstantBuffer(SE_TEXT("gizmoView"), &mapping, sizeof(mapping));
        m_Program->SetTexture(SE_TEXT("SceneDepth"), context.buffers->DepthBuffer->View());

        RenderGeometry geometry;
        geometry.Layout = &m_Layout;
        geometry.VertexBuffers = {{0, m_VertexBuffer}};
        gpu->SetViewportAndScissors(viewport);
        gpu->SetRenderTarget(pOutput);
        gpu->SetState(m_Pipeline);
        if (gpu->BindRenderGeometry(geometry))
        {
            gpu->DrawInstanced(m_Program, count, 1);
        }
    }
} // namespace SE
#endif
