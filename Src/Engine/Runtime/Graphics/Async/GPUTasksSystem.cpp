#include "GPUTasksSystem.h"

#include "GPUTask.h"
#include "GPUTasksExecutor.h"
#include "Runtime/Core/TypeSystem/Types.h"
#include "Runtime/Graphics/GPUDevice.h"

namespace SE
{
	GPUTask::GPUTask(Type type) : m_Type(type), m_SyncPoint(0), m_Context(nullptr)
	{
	}

	void GPUTask::Execute(GPUTasksContext* context)
	{
		ENGINE_ASSERT(IsState(Threading::TaskState::Queued) && m_Context == nullptr);
		SetState(Threading::TaskState::Running);

		// Perform an operation
		const auto result = run(context);

		// Process result
		if (IsCancelRequested())
		{
			SetState(Threading::TaskState::Canceled);
		}
		else if (result != Result::Ok)
		{
			LOG_WARNING("Graphic", "\'{0}\' failed with result: {1}", ToString(), ::SE::ToString(result));
			OnFail();
		}
		else
		{
			// Save task completion point (for synchronization)
			m_SyncPoint = context->GetCurrentSyncPoint();
			m_Context = context;
		}
	}

	void GPUTask::Sync()
	{
		if (m_Context != nullptr)
		{
			ENGINE_ASSERT(IsSyncing());

			// Sync and finish
			m_Context = nullptr;
			OnSync();
			OnFinish();
		}
	}

	void GPUTask::CancelSync()
	{
		ENGINE_ASSERT(IsSyncing());

		// Rollback state and cancel
		m_Context = nullptr;
		SetState(Threading::TaskState::Queued);
		Cancel();
	}

	String GPUTask::ToString() const
	{ 
	    return String::Format(SE_TEXT("GPU Async Task {0} ({1})"), ::SE::ToString(GetType()), ::SE::ToString(GetState()));
	}

	void GPUTask::Enqueue()
	{
		auto tasksSystem = GPUDevice::instance->GetTasksSystem();
		if (m_Type == Type::UploadBuffer)
		{
			tasksSystem->_highQueue.Tasks.Add(this);
		}
		else
		{
			tasksSystem->_defaultQueue.Tasks.Add(this);
		}
	}

	bool GPUTask::Run()
	{
		return true;
	}

	void GPUTask::OnCancel()
	{
		// Check if task is waiting for sync (very likely situation)
		if (IsSyncing())
		{
			// Task has been performed but is waiting for a CPU/GPU sync so we have to cancel that
			ENGINE_ASSERT(m_Context != nullptr);
			m_Context->OnCancelSync(this);
			m_Context = nullptr;
			SetState(Threading::TaskState::Canceled);
		}
		else
		{
			// Maybe we could also handle cancel event during running but not yet syncing
			ENGINE_ASSERT(!IsState(Threading::TaskState::Running));
		}

		// Base
		Task::OnCancel();
	}

    Char* ToString(GPUTask::Type value)
    {
        switch (value)
        {

            case GPUTask::Type::Custom:
				return SE_TEXT("Custom");
            case GPUTask::Type::CopyResource:
                return SE_TEXT("CopyResource");
            case GPUTask::Type::UploadTexture:
                return SE_TEXT("UploadTexture");
            case GPUTask::Type::UploadBuffer:
                return SE_TEXT("UploadBuffer");
        }
    }

    Char* ToString(GPUTask::Result value)
    {
        switch (value)
        {
            case GPUTask::Result::Ok:
                return SE_TEXT("Ok");
            case GPUTask::Result::Failed:
                return SE_TEXT("Failed");
            case GPUTask::Result::MissingResources:
                return SE_TEXT("MissingResources");
            case GPUTask::Result::MissingData:
                return SE_TEXT("MissingData");
        }
    }

    GPUTasksSystem::GPUTasksSystem()
	{
		for (auto queue : { &_highQueue, &_defaultQueue })
		{
			queue->Buffers[0].EnsureCapacity(64);
			queue->Buffers[1].EnsureCapacity(64);
		}
	}

	void GPUTasksSystem::SetExecutor(GPUTasksExecutor* value)
	{
		if (value != _executor && value)
		{
			if (_executor)
			{
				SAFE_DELETE(_executor);
			}

			_executor = value;
		}
	}

	void GPUTasksSystem::Dispose()
	{
		// Cancel all performed tasks (that are waiting for sync)
		SAFE_DELETE(_executor);

		for (auto queue : { &_highQueue, &_defaultQueue })
		{
			Threading::Task::CancelAll(queue->Buffers[0]);
			Threading::Task::CancelAll(queue->Buffers[1]);
			queue->BufferIndex = 0;
			queue->Tasks.CancelAll();
		}
	}

	void GPUTasksSystem::FrameBegin()
	{
		_executor->FrameBegin();
	}

	void GPUTasksSystem::FrameEnd()
	{
		_executor->FrameEnd();
	}

	int32 GPUTasksSystem::RequestWork(GPUTask** buffer, int32 maxCount)
	{
		int32 count = RequestWork(_highQueue, buffer, maxCount);
		if (count < maxCount)
		{
			count += RequestWork(_defaultQueue, buffer + count, maxCount - count);
		}
		return count;
	}

	int32 GPUTasksSystem::RequestWork(TaskQueue& queue, GPUTask** pBuffer, int32 maxCount)
	{
		auto& pending = queue.Buffers[queue.BufferIndex];
		auto& deferred = queue.Buffers[1 - queue.BufferIndex];
		ENGINE_ASSERT(deferred.IsEmpty());
		int32 count = 0;
		while (count < maxCount)
		{
			const int32 remaining = maxCount - count;
			const int32 offset = pending.Count();
			pending.AddUninitialized(remaining);
			const int32 taken = static_cast<int32>(queue.Tasks.try_dequeue_bulk(pending.Get() + offset, remaining));
			pending.Resize(offset + taken);

			int32 i = 0;
			for (; i < pending.Count() && count < maxCount; i++)
			{
				auto task = pending[i];
				switch (task->GetState())
				{
				case Threading::TaskState::Failed:
				case Threading::TaskState::Canceled:
				case Threading::TaskState::Finished:
					break;
				case Threading::TaskState::Queued:
					pBuffer[count++] = task;
					break;
				case Threading::TaskState::Created:
				case Threading::TaskState::Running:
				default:
					deferred.Add(task);
					break;
				}
			}
			if (i < pending.Count())
				deferred.Add(pending.Get() + i, pending.Count() - i);
			pending.Clear();

			// A full batch may contain canceled tasks. Refill from this priority first.
			if (taken < remaining)
				break;
		}

		queue.BufferIndex = 1 - queue.BufferIndex;
		return count;
	}
}
