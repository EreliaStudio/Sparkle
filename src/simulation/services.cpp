#include "simulation/services.hpp"

#include "base/exception.hpp"
#include "simulation/simulation.hpp"
#include "threading/worker_pool.hpp"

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

	Services::Services(Data data) :
		_data(std::make_shared<Data>(data))
	{
	}

	Services::Services()
	{
		static const auto global = std::make_shared<Data>();
		_data = global;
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
