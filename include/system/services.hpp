#pragma once

#include <memory>

#include "engine/spatial_query_services.hpp"
#include "threading/worker_pool.hpp"

namespace spk::Services
{
	void setWorkerCount(std::size_t count);
	[[nodiscard]] WorkerPool &workerPool();
}

namespace spk
{
	struct ServiceContainer
	{
		std::weak_ptr<const ColliderQueryService> colliders;
		std::weak_ptr<const RaycastService> raycast;
		std::weak_ptr<const ShapeCastService> shapeCast;

		[[nodiscard]] WorkerPool &workerPool() const;
	};

	[[nodiscard]] std::shared_ptr<const ServiceContainer> services(const EngineHeadless *engine = nullptr);
}
