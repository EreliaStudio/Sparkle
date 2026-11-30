#pragma once
#include "threading/worker_pool.hpp"

namespace spk::Services
{
	void setWorkerCount(std::size_t count);
	[[nodiscard]] WorkerPool &workerPool();
}
