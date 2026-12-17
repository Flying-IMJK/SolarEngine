#pragma once

#include "Runtime/Core/Thread/ConcurrentTaskQueue.h"
#include "Runtime/Core/Types/Collections/List.h"

namespace SE
{
	class GPUTask;
	class GPUDevice;
	class GPUTasksExecutor;
	class GPUTasksContext;

	/// <summary>
	/// Graphics Device work manager.
	/// </summary>
	class GPUTasksSystem
	{
		friend GPUDevice;
		friend GPUTask;
		NON_COPYABLE(GPUTasksSystem)
	private:
		struct TaskQueue
		{
			Threading::ConcurrentTaskQueue<GPUTask> Tasks;
			List<GPUTask*> Buffers[2];
			int32 BufferIndex = 0;
		};

		GPUTasksExecutor* _executor = nullptr;
		TaskQueue _highQueue;
		TaskQueue _defaultQueue;

		int32 RequestWork(TaskQueue& queue, GPUTask** pBuffer, int32 maxCount);

	public:
		GPUTasksSystem();

		/// <summary>
		/// Gets the GPU tasks executor.
		/// </summary>
		FORCE_INLINE GPUTasksExecutor* GetExecutor() const
		{
			return _executor;
		}

		/// <summary>
		/// Sets the GPU tasks executor.
		/// </summary>
		/// <param name="value">The tasks executor.</param>
		void SetExecutor(GPUTasksExecutor* value);

		/// <summary>
		/// Gets the estimated number of tasks in both concurrent queues.
		/// </summary>
		FORCE_INLINE int32 GetTaskCount() const
		{
			return _highQueue.Tasks.Count() + _defaultQueue.Tasks.Count();
		}

	public:
		/// <summary>
		/// Clears asynchronous resources loading queue and cancels all tasks.
		/// </summary>
		void Dispose();

	public:
		/// <summary>
		/// On begin rendering frame.
		/// </summary>
		void FrameBegin();

		/// <summary>
		/// On end rendering frame.
		/// </summary>
		void FrameEnd();

	public:
		/// <summary>
		/// Requests buffer uploads first, then fills the remaining slots with default tasks.
		/// Only the GPU tasks executor may consume the queues.
		/// </summary>
		/// <param name="buffer">The output buffer.</param>
		/// <param name="maxCount">The maximum allowed amount of tasks to get.</param>
		/// <returns>The amount of tasks added to the buffer.</returns>
		int32 RequestWork(GPUTask** buffer, int32 maxCount);
	};
}
