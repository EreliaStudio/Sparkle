#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <typeinfo>
#include <utility>
#include <vector>

#include "geometry/ray.hpp"
#include "math/rect2d.hpp"
#include "simulation/collision/collider.hpp"
#include "simulation/collision/spatial_query_services.hpp"
#include "simulation/constants.hpp"
#include "simulation/entity.hpp"
#include "simulation/services.hpp"
#include "simulation/system_collection.hpp"

namespace spk
{
	namespace Light
	{
		class Contributor;
	}
	struct UpdateContext;

	class Simulation : public SystemCollection
	{
	private:
		using SystemCollection::registerSystem;
		using SystemCollection::unregisterSystem;

		friend class Collider;
		friend class ShapeCastService;
		friend Services services(const Simulation *engine);

		Geometry::BVH _collisionBVH;
		ColliderQueryService _colliderQueryService;
		IntersectionService _intersectionService;
		RaycastService _raycastService;
		ShapeCastService _shapeCastService;
		const Services _services;
		Entity _root;
		spk::Rect2D _geometry{};
		std::mutex _lightRegistrationMutex;
		std::uint64_t _lastLightRegistrationOrder = 0;
		Registry<Light::Contributor, Simulation *>::OnEditionContract _lightAdditionContract;

	public:
		using Constants = SimulationConstants;

		Simulation();
		virtual ~Simulation();

		void addEntity(Entity *entity);
		void removeEntity(Entity *entity);

		template <typename TSystemType, typename... TArgs>
			requires std::derived_from<TSystemType, System>
		TSystemType &addSystem(TArgs &&...args)
		{
			for (const auto &existing : systems())
			{
				const System &existingSystem = *existing;
				if (typeid(existingSystem) == typeid(TSystemType))
				{
					throw std::logic_error("An engine can only own one system of each concrete type");
				}
			}

			std::unique_ptr<TSystemType> system =
				std::make_unique<TSystemType>(std::forward<TArgs>(args)...);

			TSystemType &result = *system;
			result.attach(this);
			registerSystem(std::move(system));

			return result;
		}

		void removeSystem(System &system);

		[[nodiscard]] Entity &root() noexcept;
		[[nodiscard]] const Entity &root() const noexcept;

		void handleGeometryChange(const spk::Rect2D &geometry);
		[[nodiscard]] const spk::Rect2D &geometry() const noexcept;
		void updateState(UpdateContext &context);
	};
}
