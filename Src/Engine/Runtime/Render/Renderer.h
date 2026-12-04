#pragma once

#include <Runtime/Core/Math/Vector3.h>
#include <Runtime/API.h>

namespace SE
{
    class SceneRenderTask;
    struct RenderContext;
    class GPUTexture;

    // <summary>
    /// High-level rendering service.
    /// </summary>
    class SE_API_RUNTIME Renderer
    {
    public:
        /// <summary>
        /// 执行输入任务的渲染
        /// </summary>
        /// <param name="task">The scene rendering task.</param>
        static void Render(SceneRenderTask* task);

        // Captures a consecutive range of sky faces on the render thread, before GBuffer.
        // Returns false if no complete range could be submitted.
        static bool CaptureSky(RenderContext& context, const Float3& position, GPUTexture* target, int32 firstFace, int32 faceCount);

//        /// <summary>
//        /// Draws scene objects depth (to the output Z buffer). The output must be depth texture to write hardware depth to it.
//        /// </summary>
//        /// <param name="context">The GPU commands context to use.</param>
//        /// <param name="task">Render task to use it's view description and the render buffers.</param>
//        /// <param name="output">The output texture. Must be valid and created.</param>
//        /// <param name="customActors">The custom set of actors to render. If empty, the loaded scenes will be rendered.</param>
//        static void DrawSceneDepth(GPUContext* context, SceneRenderTask* task, GPUTexture* output, const Array<Actor*, HeapAllocation>& customActors);
//
//        /// <summary>
//        /// Draws postFx material to the render target.
//        /// </summary>
//        /// <param name="context">The GPU commands context to use.</param>
//        /// <param name="renderContext">The rendering context.</param>
//        /// <param name="material">The material to render. It must be a post fx material.</param>
//        /// <param name="output">The output texture. Must be valid and created.</param>
//        /// <param name="input">The input texture. It's optional.</param>
//        static void DrawPostFxMaterial(GPUContext* context, API_PARAM(Ref) const RenderContext& renderContext, MaterialBase* material, GPUTexture* output, GPUTextureView* input);
//
//        /// <summary>
//        /// Invoked drawing of the scene objects (collects draw calls into RenderList for a given RenderContext).
//        /// </summary>
//        /// <param name="renderContext">The rendering context.</param>
//        /// <param name="customActors">The custom set of actors to render. If empty, the loaded scenes will be rendered.</param>
//        static void DrawActors(API_PARAM(Ref) RenderContext& renderContext, API_PARAM(DefaultValue=null) const Array<Actor*, HeapAllocation>& customActors);
    };


} // SE

