
#include <Runtime/Render/Renderer.h>

#include <Runtime/Core/Profiler/ProfilerCPU.h>
#include <Runtime/Core/Profiler/ProfilerGPU.h>
#include <Runtime/Core/Systems.h>
#include <Runtime/Core/Thread/JobSystem.h>

#include <Runtime/Graphics/Base/GPULimits.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/RenderTargetPool.h>
#include <Runtime/Graphics/Viewport.h>
#include <Runtime/Render/RenderBuffers.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RenderFeatures/PhysicalSky.h>
#include <Runtime/Render/RenderFeatures/SkyLightRender.h>
#include <Runtime/Render/RenderFeatures/SkyAtmospherePreCompute.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Render/RenderPass/AutoExposurePass.h>
#include <Runtime/Render/RenderPass/ColorGradingPass.h>
#include <Runtime/Render/RenderPass/FXAA.h>
#include <Runtime/Render/RenderPass/ForwardPass.h>
#include <Runtime/Render/RenderPass/GBufferPass.h>
#include <Runtime/Render/RenderPass/GizmosPass.h>
#include <Runtime/Render/RenderPass/HZBPass.h>
#include <Runtime/Render/RenderPass/LightPass.h>
#include <Runtime/Render/RenderPass/LocalExposurePass.h>
#include <Runtime/Render/RenderPass/PostProcessingPass.h>
#include <Runtime/Render/RenderPass/ShadowPass.h>
#include <Runtime/Render/RenderPass/SSRPass.h>
#include <Runtime/Render/RenderPass/WaterPass.h>
#include <Runtime/Render/RenderTask.h>
#include <Runtime/Render/RendererPass.h>
#include <Runtime/Render/Utils/RendererAllocation.hpp>

#include "RenderPass/ExponentialHeightFogPass.h"

namespace SE
{

	namespace
    {
        struct RendererData
        {
            List<RendererPassBase*>    PassList = List<RendererPassBase*>(64);
            SkyAtmospherePreCompute    AtmospherePreCompute;
            PhysicalSky                Sky;
            SkyLightRender             SkyLight;
            ExponentialHeightFogPass HeightFog;

        } *rendererData;
    }

	class RendererSystem : public ISystem
	{
		ENGINE_SYSTEM(RendererSystem)
	public:
        RendererSystem() : ISystem(SE_TEXT("Renderer"), 20) {}

	protected:
        bool OnInit() override;
		void OnDispose() override;
	};

	ENGINE_SYSTEM_REGISTER(RendererSystem)

	bool RendererSystem::OnInit()
	{
		GPUDevice* device = GPUDevice::instance;

        constexpr FormatSupport sceneRequired = FormatSupport::Texture2D | FormatSupport::RenderTarget | FormatSupport::Blendable | FormatSupport::ShaderSample;
        if ((device->GetPixelFormatFeatures(PixelFormat::R32G32B32A32_Float).Support & sceneRequired) != sceneRequired)
        {
            LOG_ERROR("Render", "Physical scene lighting requires blendable/sampleable RGBA32F render targets.");
            return false;
        }

        // Initialize
        if (!device->GetMainContext()->LoadDefaultResources())
		{
			LOG_FATAL("Graphic", "Cannot load default resources.");
			return false;
		}

		rendererData = New<RendererData>();

		rendererData->PassList.Add(&GBufferPass::Instance());
		rendererData->PassList.Add(&ShadowsPass::Instance());
		rendererData->PassList.Add(&LightPass::Instance());
        rendererData->PassList.Add(&HZBPass::Instance());
        rendererData->PassList.Add(&SSRPass::Instance());
        rendererData->PassList.Add(&WaterPass::Instance());
        rendererData->PassList.Add(&ForwardPass::Instance());
	    rendererData->PassList.Add(&ExponentialHeightFogPass::Instance());
        rendererData->PassList.Add(&AutoExposurePass::Instance());
        rendererData->PassList.Add(&LocalExposurePass::Instance());
        rendererData->PassList.Add(&ColorGradingPass::Instance());
        rendererData->PassList.Add(&PostProcessingPass::Instance());
		rendererData->PassList.Add(&FXAA::Instance());
#if SE_EDITOR
        rendererData->PassList.Add(&GizmosPass::Instance());
#endif

		// Init child services
		for (int32 i = 0; i < rendererData->PassList.Count(); i++)
		{
			if (!rendererData->PassList[i]->Init())
			{
				LOG_FATAL("Render", "Cannot init {0}. Please see a log file for more info.", rendererData->PassList[i]->ToString());
				return false;
			}
		}

		return ISystem::OnInit();
	}

	void RendererSystem::OnDispose()
	{
	    for (int32 i = 0; i < rendererData->PassList.Count(); i++)
	    {
	        rendererData->PassList[i]->Dispose();
	    }

        Delete(rendererData);
        ISystem::OnDispose();
	}

	void RenderPath(SceneRenderTask* task, RenderContext& renderContext, RenderContextBatch& renderContextBatch);
	void RenderAntiAliasingPass(RenderContext& renderContext, GPUTexture* input, GPUTextureView* output, const Viewport& outputViewport);

    bool Renderer::CaptureSky(RenderContext& context, const Float3& position, GPUTexture* target, int32 firstFace, int32 faceCount)
    {
        const int32 endFace = firstFace + faceCount;
        auto buffers = context.buffers;
        if (!target || firstFace < 0 || faceCount < 1 || endFace > 6 || !context.list->SkyID.IsValid())
            return false;
        const bool physical = context.list->SkyAtmosphere != nullptr;
        if (physical)
        {
            if (!buffers->SkyAtmosphereCaptureBaseReady)
                return false;
            // If the shared base LUTs changed mid-capture, redraw the prefix with the new atmosphere.
            if (firstFace && Platform::MemoryCompare(&buffers->CaptureAtmosphere, &buffers->SkyAtmosphereCachedParameters,
                                                      sizeof(SkyAtmosphereParameters)) != 0)
                firstFace = 0;
            if (firstFace == 0 && !rendererData->AtmospherePreCompute.PrepareCapture(context, position))
                return false;
        }
        else if (!context.list->Sky)
            return false;

        auto gpu = context.gpuContext;
        gpu->SetViewportAndScissors(target->Width(), target->Height());
        bool submitted = true;
        for (int32 face = firstFace; face < endFace; ++face)
        {
            gpu->SetRenderTarget(target->View(face, 0));
            submitted = physical ? rendererData->Sky.CaptureFace(context, face) : context.list->Sky->CaptureFace(context, face);
            if (!submitted)
                break;
        }
        gpu->ResetRenderTarget();
        gpu->SetViewportAndScissors(context.task->GetViewport());
        return submitted;
    }

    void Renderer::Render(SceneRenderTask* task)
	{
		// 清理上下文状态、设置Viewport
		GPUContext* context = GPUDevice::instance->GetMainContext();
		context->ClearState();
		context->FlushState();
		const Viewport viewport = task->GetViewport();
		context->SetViewportAndScissors(viewport);

		// Prepare render context
		RenderContext renderContext(task);
		renderContext.list = RenderList::GetFromPool();
		renderContext.gpuContext = context;
		task->CollectPostFxVolumes(renderContext);
		renderContext.list->BlendSettings();

		RenderContextBatch renderContextBatch(task);
		renderContextBatch.Contexts.Add(renderContext);

		task->OnPreRender(renderContext);
		RenderPath(task, renderContext, renderContextBatch);
		task->OnPostRender(renderContext);

		// Copy back the view (modified during rendering with rendering state like TAA frame index and jitter)
		task->View = renderContext.view;

		// Cleanup
		for (const auto& e : renderContextBatch.Contexts)
		{
			RenderList::ReturnToPool(e.list);
		}
	}

	void RenderPath(SceneRenderTask* task, RenderContext& renderContext, RenderContextBatch& renderContextBatch)
	{
		auto context = renderContext.gpuContext;
		auto& view = renderContext.view;
		ENGINE_ASSERT(renderContext.buffers && renderContext.buffers->GetWidth() > 0);

		// Prepare
		view.Prepare(renderContext);
		renderContext.buffers->Prepare();
		ShadowsPass::Instance().Prepare();

		renderContextBatch.GetMainContext() = renderContext;

		// Build batch of render contexts (main view and shadow projections)
		{
			PROFILE_CPU_NAMED("Collect Draw Calls");
			// view.Pass.SetFlags(DrawPass::GBuffer, DrawPass::Forward, DrawPass::Distortion);

			bool drawShadows = /*!isGBufferDebug && EnumHasAnyFlags(view.Flags, ViewFlags::Shadows) && */ShadowsPass::Instance().IsReady();
			if (drawShadows)
			{
				ShadowsPass::Instance().SetupShadows(renderContext, renderContextBatch);
			}

			// Dispatch drawing (via JobSystem - multiple job batches for every scene)
			Threading::JobSystem::SetJobStartingOnDispatch(false);
			task->OnCollectDrawCalls(renderContextBatch, SceneRendering::DrawCategory::SceneDraw);
			task->OnCollectDrawCalls(renderContextBatch, SceneRendering::DrawCategory::SceneDrawAsync);

			// Wait for async jobs to finish
			Threading::JobSystem::SetJobStartingOnDispatch(true);
			for (const uint64 label : renderContextBatch.WaitLabels)
			{
				Threading::JobSystem::Wait(label);
			}
			renderContextBatch.WaitLabels.Clear();
		}
		
		// Sort draw calls
		{
			PROFILE_CPU_NAMED("Sort Draw Calls");
			renderContext.list->SortDrawCalls(renderContext, false, DrawCallsListType::GBuffer);
			renderContext.list->SortDrawCalls(renderContext, false, DrawCallsListType::GBufferNoDecals);
			renderContext.list->SortDrawCalls(renderContext, false, DrawCallsListType::Water);
            renderContext.list->SortDrawCalls(renderContext, true, DrawCallsListType::Forward);
			renderContext.list->SortDrawCalls(renderContext, false, DrawCallsListType::Distortion);
			/*if (setup.UseMotionVectors)
			{
				renderContext.list->SortDrawCalls(renderContext, false, DrawCallsListType::MotionVectors);
			}*/
			for (int32 i = 1; i < renderContextBatch.Contexts.Count(); i++)
			{
				auto& shadowContext = renderContextBatch.Contexts[i];
				shadowContext.list->SortDrawCalls(shadowContext, false, DrawCallsListType::Depth);
				shadowContext.list->SortDrawCalls(shadowContext, false, shadowContext.list->ShadowDepthDrawCallsList, renderContext.list->DrawCalls);
			}
		}

		// Atmosphere generation only uses parameters and view matrices
		if (renderContext.list->SkyAtmosphere)
		{
            rendererData->AtmospherePreCompute.Update(renderContext, renderContext.list->SkyAtmosphere);
		}

        rendererData->SkyLight.UpdateEnvironment(renderContext);

        // Get the light accumulation buffer
        // Scene radiance is unexposed here; sunlight can exceed half-float range.
        auto            outputFormat = PixelFormat::R32G32B32A32_Float;
        GPUTextureFlags tempFlags    = GPUTextureFlags::ShaderResource | GPUTextureFlags::RenderTarget;
        if (GPUDevice::instance->GetGPULimits().HasCompute)
		{
			tempFlags = EnumAddFlags(tempFlags, GPUTextureFlags::UnorderedAccess);
		}
		auto tempDesc = GPUTextureDescription::New2D(renderContext.buffers->GetWidth(), renderContext.buffers->GetHeight(), outputFormat, tempFlags);
		auto lightBuffer = RenderTargetPool::Get(tempDesc);
		RENDER_TARGET_POOL_SET_NAME(lightBuffer, "LightBuffer");

		// GBuffer
		GBufferPass::Instance().Execute(renderContext, lightBuffer, rendererData->Sky);
        HZBPass::Instance().Render(renderContext);

		// Render lighting
		renderContextBatch.GetMainContext() = renderContext; // Sync render context in batch with the current value
		LightPass::Instance().RenderLight(renderContextBatch, *lightBuffer);

        rendererData->SkyLight.Render(renderContext, lightBuffer);
        auto frameBuffer = RenderTargetPool::Get(tempDesc);
        RENDER_TARGET_POOL_SET_NAME(frameBuffer, "FrameBuffer");
        if (WaterPass::Instance().Render(renderContext, lightBuffer, frameBuffer, rendererData->SkyLight, rendererData->HeightFog))
        {
            Swap(lightBuffer, frameBuffer);
        }
        else
        {
            rendererData->HeightFog.Render(renderContext, lightBuffer->View());
        }

        // Run forward pass
		ForwardPass::Instance().Render(renderContext, lightBuffer, frameBuffer);

		// Cleanup
		context->ResetRenderTarget();
		context->FlushState();
		RenderTargetPool::Release(lightBuffer);

		const Viewport outputViewport = task->GetOutputViewport();
        GPUTextureView* outputView     = task->GetOutputView();

        auto tempBuffer = RenderTargetPool::Get(tempDesc);
        if (tempBuffer)
        {
            RENDER_TARGET_POOL_SET_NAME(tempBuffer, "TempBuffer");
            PostProcessingPass::Instance().Render(renderContext, frameBuffer, tempBuffer);
            Swap(frameBuffer, tempBuffer);
        }

        // Cleanup
        context->ResetRenderTarget();
        context->FlushState();

        // After-Tonemapping materials belong after FXAA; editor overlays and spatial upscaling
        // follow before the GUI presents the view. An unavailable post process copies its input.
        RenderAntiAliasingPass(renderContext, frameBuffer, outputView, outputViewport);

#if SE_EDITOR
        if (view.DrawGizmos)
            GizmosPass::Instance().Render(renderContext, outputView, outputViewport);
#endif

        RenderTargetPool::Release(tempBuffer);
        RenderTargetPool::Release(frameBuffer);
    }

    void RenderAntiAliasingPass(RenderContext& renderContext, GPUTexture* input, GPUTextureView* output, const Viewport& outputViewport)
    {
        auto context = renderContext.gpuContext;
        context->SetViewportAndScissors(outputViewport);

        FXAA::Instance().Render(renderContext, input, output);

		/*const auto aaMode = renderContext.list->Settings.AntiAliasing.Mode;
		if (aaMode == AntialiasingMode::FastApproximateAntialiasing)
		{
			FXAA::Instance().Render(renderContext, input, output);
		}
		else if (aaMode == AntialiasingMode::SubpixelMorphologicalAntialiasing)
		{
			SMAA::Instance()->Render(renderContext, input, output);
		}
		else
		{
			PROFILE_GPU("Copy frame");
			context->SetRenderTarget(output);
			context->Draw(input);
		}*/
    }

} // namespace SE
