#include "system/services.hpp"

#include "engine/engine_headless.hpp"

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

namespace spk
{
	WorkerPool &ServiceContainer::workerPool() const
	{
		return Services::workerPool();
	}

	std::shared_ptr<const ServiceContainer> services(const EngineHeadless *engine)
	{
		if (engine != nullptr)
		{
			return engine->_services;
		}
		static const auto global = std::make_shared<const ServiceContainer>();
		return global;
	}
}
