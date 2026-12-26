#include "engine/ecs/services.hpp"

#include "core/base/exception.hpp"
#include "engine/ecs/simulation.hpp"
#include "core/threading/worker_pool.hpp"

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

namespace spk
{
	void Services::setWorkerCount(std::size_t count)
	{
		auto &state = service();
		const std::scoped_lock lock(state.mutex);
		if (count == 0 || state.pool)
		{
			throw Exception("Configure a positive worker count before initializing the shared worker pool");
		}
		state.workerCount = count;
	}

	WorkerPool &Services::workerPool()
	{
		auto &state = service();
		const std::scoped_lock lock(state.mutex);
		if (!state.pool)
		{
			state.pool.emplace(state.workerCount);
		}
		return *state.pool;
	}

	Services::Services(std::shared_ptr<Data> data) :
		_data(std::move(data))
	{
	}

	Services::Services()
	{
		static const auto global = std::make_shared<Data>();
		_data = global;
	}

	void Services::setContactTracker(CollisionContactTracker *tracker) noexcept
	{
		_data->contactTracker = tracker;
	}

	const Services::Data *Services::operator->() const noexcept
	{
		return _data.get();
	}

	WorkerPool &Services::Data::workerPool() const
	{
		return Services::workerPool();
	}

	Services services(const Simulation *engine)
	{
		if (engine != nullptr)
		{
			return engine->_services;
		}
		return Services{};
	}
}
