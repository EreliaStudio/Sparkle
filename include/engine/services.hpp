#pragma once

#include <memory>

#include "engine/collision/spatial_query_services.hpp"
#include "threading/worker_pool.hpp"

namespace spk
{
	// Copies share non-owning service pointers. Access and engine destruction must
	// be externally serialized; copying a handle does not extend engine lifetime.
	class Services final
	{
	private:
		friend class EngineHeadless;

		struct Data
		{
			ColliderQueryService *colliders = nullptr;
			IntersectionService *intersection = nullptr;
			RaycastService *raycast = nullptr;
			ShapeCastService *shapeCast = nullptr;

			[[nodiscard]] WorkerPool &workerPool() const;
		};

		std::shared_ptr<Data> _data;

		explicit Services(Data data);

	public:
		Services();
		Services(const Services &) = default;
		Services &operator=(const Services &) = default;

		[[nodiscard]] const Data *operator->() const noexcept;
		[[nodiscard]] bool operator==(const Services &) const noexcept = default;

		static void setWorkerCount(std::size_t count);
		[[nodiscard]] static WorkerPool &workerPool();
	};

	[[nodiscard]] Services services(const EngineHeadless *engine = nullptr);
}
