
#include "SceneRendering.h"

#include <Runtime/Render/RenderList.h>
#include <Runtime/Core/Profiler/ProfilerCPU.h>
#include <Runtime/Core/Thread/JobSystem.h>
#include <Runtime/Core/Thread/Threading.h>
#include <Runtime/Level/Actor.h>
#include <Runtime/Level/Actors/PostFxVolume.h>
#include <Runtime/Level/Actors/WaterSimulation.h>

namespace SE
{
	ISceneRenderingListener::~ISceneRenderingListener()
	{
		for (SceneRendering* scene : _scenes)
		{
			scene->m_Listeners.Remove(this);
		}
	}

	void ISceneRenderingListener::ListenSceneRendering(SceneRendering* scene)
	{
		if (!_scenes.Contains(scene))
		{
			_scenes.Add(scene);
			scene->m_Listeners.Add(this);
		}
	}


	void SceneRendering::Draw(RenderContextBatch& renderContextBatch, DrawCategory category)
	{
		Threading::ScopeLock lock(Locker);
		if (category == PreRender)
		{
			// Register scene
			for (const auto& renderContext : renderContextBatch.Contexts)
			{
			    renderContext.list->Scenes.Add(this);
			}

			// Add additional lock during scene rendering (prevents any Actors cache modifications on content streaming threads - eg. when model residency changes)
			Locker.Lock();
		}
		else if (category == PostRender)
		{
			// Release additional lock
			Locker.Unlock();
		}

		auto& view = renderContextBatch.GetMainContext().view;
		auto& list = Actors[(int32)category];
		m_DrawListData = list.Get();
		m_DrawListSize = list.Count();
		m_DrawBatch = &renderContextBatch;

		// Setup frustum data
		const int32 frustumsCount = renderContextBatch.Contexts.Count();
		m_DrawFrustumsData.Resize(frustumsCount);
		for (int32 i = 0; i < frustumsCount; i++)
		{
		    m_DrawFrustumsData.Get()[i] = renderContextBatch.Contexts.Get()[i].view.cullingFrustum;
		}

		// Draw all visual components
		m_DrawListIndex = -1;
		if (m_DrawListSize >= 64 && category == SceneDrawAsync && renderContextBatch.EnableAsync)
		{
			// Run in async via Job System
			Function<void(int32)> func = CreateFunc<SceneRendering, &SceneRendering::DrawActorsJob>(this);
			const uint64 waitLabel = Threading::JobSystem::Dispatch(func, Threading::JobSystem::GetThreadsCount());
			renderContextBatch.WaitLabels.Add(waitLabel);
		}
		else
		{
			// Scene is small so draw on a main-thread
			DrawActorsJob(0);
		}

#if SE_EDITOR
		if (EnumHasAnyFlags(view.Pass, DrawPass::GBuffer) && category == SceneDraw)
		{
			// Draw physics shapes
			/*if (EnumHasAnyFlags(view.Flags, ViewFlags::PhysicsDebug) || view.Mode == ViewMode::PhysicsColliders)
			{
				const PhysicsDebugCallback* physicsDebugData = PhysicsDebug.Get();
				for (int32 i = 0; i < PhysicsDebug.Count(); i++)
				{
					physicsDebugData[i](view);
				}
			}*/

			// Draw light shapes
			/*if (EnumHasAnyFlags(view.Flags, ViewFlags::LightsDebug))
			{
				const LightsDebugCallback* lightsDebugData = LightsDebug.Get();
				for (int32 i = 0; i < LightsDebug.Count(); i++)
				{
					lightsDebugData[i](view);
				}
			}*/
		}
#endif
	}

	void SceneRendering::Clear()
	{
		Threading::ScopeLock lock(Locker);
		for (auto* listener : m_Listeners)
		{
			listener->OnSceneRenderingClear(this);
			listener->_scenes.Remove(this);
		}
		m_Listeners.Clear();
        m_PostFxVolumes.Clear();
        m_WaterSimulations.Clear();
		for (auto& e : Actors)
		{
			e.Clear();
		}
        for (auto& e : FreeActors)
        {
            e.Clear();
        }
	}

    void SceneRendering::AddWaterSimulation(WaterSimulation* pSimulation)
    {
        Threading::ScopeLock lock(Locker);
        if (m_WaterSimulations.HasItems())
        {
            LOG_WARNING("Render", "Multiple WaterSimulation actors enabled. Last registered {0} takes precedence over {1}.",
                        pSimulation->GetID(), m_WaterSimulations.Last()->GetID());
        }
        m_WaterSimulations.Add(pSimulation);
    }

    void SceneRendering::RemoveWaterSimulation(WaterSimulation* pSimulation)
    {
        Threading::ScopeLock lock(Locker);
        m_WaterSimulations.RemoveKeepOrder(pSimulation);
    }

    void SceneRendering::AddPostFxVolume(PostFxVolume* pVolume)
    {
        Threading::ScopeLock lock(Locker);
        m_PostFxVolumes.AddUnique(pVolume);
    }

    void SceneRendering::RemovePostFxVolume(PostFxVolume* pVolume)
    {
        Threading::ScopeLock lock(Locker);
        m_PostFxVolumes.RemoveKeepOrder(pVolume);
    }

    void SceneRendering::CollectPostFxVolumes(RenderContext& renderContext)
    {
        for (const auto* volume : m_PostFxVolumes)
        {
            volume->Collect(renderContext);
        }
    }

	void SceneRendering::AddRender(RenderActor* render, int32& key)
	{
	    ENGINE_ASSERT(render != nullptr)

		if (key != -1)
		{
		    return;
		}

		const int32 category = render->RenderGetDrawCategory();
		Threading::ScopeLock lock(Locker);
        auto& list = Actors[category];
        if (FreeActors[category].HasItems())
        {
            // Use existing item
            key = FreeActors[category].Pop();
        }
        else
        {
            // Add a new item
            key = list.Count();
            list.AddOne();
        }
		auto& e = list[key];
		e.render = render;
		e.LayerMask = render->RenderGetLayerMask();
		e.Bounds = render->RenderGetSphere();
		e.NoCulling = render->m_DrawNoCulling;
		for (auto* listener : m_Listeners)
		{
		    listener->OnSceneRenderingAddActor(render);
		}
	}

	void SceneRendering::UpdateRender(RenderActor* render, int32& key)
	{
	    ENGINE_ASSERT(render != nullptr)

		const int32 category = render->RenderGetDrawCategory();
		Threading::ScopeLock lock(Locker);
		auto& list = Actors[category];
		if (list.Count() <= key) // Ignore invalid key softly
			return;
		auto& e = list[key];
		if (e.render == render)
		{
			for (auto* listener : m_Listeners)
			{
				listener->OnSceneRenderingUpdateActor(render, e.Bounds);
			}
			e.LayerMask = render->RenderGetLayerMask();
			e.Bounds = render->RenderGetSphere();
		}
	}

	void SceneRendering::RemoveRender(RenderActor* render, int32& key)
	{
	    ENGINE_ASSERT(render != nullptr)

		const int32 category = render->RenderGetDrawCategory();
		Threading::ScopeLock lock(Locker);
		auto& list = Actors[category];
		if (list.Count() > key) // Ignore invalid key softly (eg. list after batch clear during scene unload)
		{
			auto& e = list.Get()[key];
			if (e.render == render)
			{
				for (auto* listener : m_Listeners)
				{
					listener->OnSceneRenderingRemoveActor(render);
				}
				e.render = nullptr;
				e.LayerMask = 0;
				FreeActors[category].Push(key); 
			}
		}
		key = -1;
	}

	FORCE_INLINE bool FrustumsListCull(const BoundingSphere& bounds, const List<BoundingFrustum>& frustums)
	{
		const int32 count = frustums.Count();
		const BoundingFrustum* data = frustums.Get();
		for (int32 i = 0; i < count; i++)
		{
			if (data[i].Intersects(bounds))
				return true;
		}
		return false;
	}

#define FOR_EACH_BATCH_ACTOR const int64 count = m_DrawListSize; while (true) { const int64 index = Platform::AtomicIncrement(&m_DrawListIndex); if (index >= count) break; auto e = m_DrawListData[index];
#define CHECK_ACTOR ((view.RenderLayersMask.Mask & e.LayerMask) && (e.NoCulling || FrustumsListCull(e.Bounds, m_DrawFrustumsData)))
#define CHECK_ACTOR_SINGLE_FRUSTUM ((view.RenderLayersMask.Mask & e.LayerMask) && (e.NoCulling || view.cullingFrustum.Intersects(e.Bounds)))

#if SCENE_RENDERING_USE_PROFILER_PER_ACTOR
#define DRAW_ACTOR(mode) PROFILE_CPU_ACTOR(e.Actor); e.Actor->Draw(mode)
#else
#define DRAW_ACTOR(mode) e.Actor->Draw(mode)
#endif

	void SceneRendering::DrawActorsJob(int32)
	{
		PROFILE_CPU();
		auto& mainContext = m_DrawBatch->GetMainContext();
		const auto& view = mainContext.view;
		if (view.IsOfflinePass)
		{
			// Offline pass with additional static flags culling
			const int64 count = m_DrawListSize;
			while (true)
			{
				const int64 index = Platform::AtomicIncrement(&m_DrawListIndex);
				if (index >= count)
				{
					break;
				}
				auto e = m_DrawListData[index];
				e.Bounds.Center -= view.Origin;
				if (CHECK_ACTOR && view.StaticFlagsMask != StaticMask::None && e.render->RenderGetStaticFlags() == view.StaticFlagsMask)
				{
					e.render->RenderDraw(*m_DrawBatch);
				}
			}
		}
		else if (view.Origin.IsZero() && m_DrawFrustumsData.Count() == 1)
		{
			// Fast path for no origin shifting with a single context
			const int64 count = m_DrawListSize;
			while (true)
			{
				const int64 index = Platform::AtomicIncrement(&m_DrawListIndex);
				if (index >= count)
				{
					break;
				}
				auto e = m_DrawListData[index];
				if (CHECK_ACTOR_SINGLE_FRUSTUM)
				{
					e.render->RenderDraw(mainContext);
				}
			}
		}
		else if (view.Origin.IsZero())
		{
			// Fast path for no origin shifting
			const int64 count = m_DrawListSize;
			while (true)
			{
				const int64 index = Platform::AtomicIncrement(&m_DrawListIndex);
				if (index >= count)
				{
					break;
				}
				auto e = m_DrawListData[index];
				if (CHECK_ACTOR)
				{
					e.render->RenderDraw(*m_DrawBatch);
				}
			}
		}
		else
		{
			const int64 count = m_DrawListSize;
			while (true)
			{
				const int64 index = Platform::AtomicIncrement(&m_DrawListIndex);
				if (index >= count)
				{
					break;
				}
				auto e = m_DrawListData[index];
				e.Bounds.Center -= view.Origin;
				if (CHECK_ACTOR)
				{
					e.render->RenderDraw(*m_DrawBatch);
				}
			}
		}
	}
} // SE
