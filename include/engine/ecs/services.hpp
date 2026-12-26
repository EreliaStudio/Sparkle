#pragma once

#include <cstddef>
#include <memory>

#include "core/geometry/bvh.hpp"

namespace spk
{
	class ColliderBroadPhaseService;
	class CollisionContactTracker;
	class IntersectionService;
	class RaycastService;
	class ShapeCastService;
	class Simulation;
	struct SimulationRuntime;
	class WorkerPool;

	// Copies share non-owning service pointers. Access and engine destruction must
	// be externally serialized; copying a handle does not extend engine lifetime.
	namespace Light
	{
		class Scene;
	}

	class Services final
	{
	private:
		friend class Simulation;
		friend struct SimulationRuntime;

		struct Data
		{
			std::unique_ptr<Geometry::BVH::Instance> bvh = std::make_unique<Geometry::BVH::Instance>();
			CollisionContactTracker *contactTracker = nullptr;
			ColliderBroadPhaseService *colliders = nullptr;
			IntersectionService *intersection = nullptr;
			RaycastService *raycast = nullptr;
			ShapeCastService *shapeCast = nullptr;
			Light::Scene *lightScene = nullptr;

			[[nodiscard]] WorkerPool &workerPool() const;
		};

		std::shared_ptr<Data> _data;

		explicit Services(std::shared_ptr<Data> data);

	public:
		Services();
		Services(const Services &) = default;
		Services &operator=(const Services &) = default;

		[[nodiscard]] const Data *operator->() const noexcept;
		[[nodiscard]] bool operator==(const Services &) const noexcept = default;
		void setContactTracker(CollisionContactTracker *tracker) noexcept;

		static void setWorkerCount(std::size_t count);
		[[nodiscard]] static WorkerPool &workerPool();
	};

	[[nodiscard]] Services services(const Simulation *engine = nullptr);
}
