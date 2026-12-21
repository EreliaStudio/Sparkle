#pragma once

#include <cstddef>
#include <memory>

namespace spk
{
	class ColliderQueryService;
	class IntersectionService;
	class RaycastService;
	class ShapeCastService;
	class Simulation;
	class WorkerPool;

	// Copies share non-owning service pointers. Access and engine destruction must
	// be externally serialized; copying a handle does not extend engine lifetime.
	class Services final
	{
	private:
		friend class Simulation;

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

	[[nodiscard]] Services services(const Simulation *engine = nullptr);
}
