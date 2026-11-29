#include "system/services.hpp"

#include <mutex>
#include <optional>

namespace
{
	struct WorkerPoolService
	{
		std::mutex mutex;
		std::size_t workerCount = 4;
		std::optional<spk::WorkerPool> pool;
	};

	WorkerPoolService &service()
	{
		static WorkerPoolService instance;
		return instance;
	}
}

namespace spk::Services
{
	void setWorkerCount(std::size_t count)
	{
		auto &state = service();
		const std::scoped_lock lock(state.mutex);
		if (count == 0 || state.pool)
		{
			throw Exception("Configure a positive worker count before initializing the shared worker pool");
		}
		state.workerCount = count;
	}

	WorkerPool &workerPool()
	{
		auto &state = service();
		const std::scoped_lock lock(state.mutex);
		if (!state.pool)
		{
			state.pool.emplace(state.workerCount);
		}
		return *state.pool;
	}
}
