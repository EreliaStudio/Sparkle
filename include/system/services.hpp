#pragma once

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
		const ColliderQueryService *colliders = nullptr;
		const RaycastService *raycast = nullptr;
		const ShapeCastService *shapeCast = nullptr;

		[[nodiscard]] WorkerPool &workerPool() const;
	};

	[[nodiscard]] const ServiceContainer *services(const EngineHeadless *engine = nullptr) noexcept;
}
