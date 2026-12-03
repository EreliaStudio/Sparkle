#pragma once

#include <memory>

#include "engine/spatial_query_services.hpp"
#include "threading/worker_pool.hpp"

namespace spk::Services
{
	void setWorkerCount(std::size_t count);
	[[nodiscard]] WorkerPool &workerPool();

	struct Data
	{
		ColliderQueryService *colliders = nullptr;
		RaycastService *raycast = nullptr;
		ShapeCastService *shapeCast = nullptr;

		[[nodiscard]] WorkerPool &workerPool() const;
	};
}

namespace spk
{
	[[nodiscard]] std::shared_ptr<const Services::Data> services(const EngineHeadless *engine = nullptr);
}
