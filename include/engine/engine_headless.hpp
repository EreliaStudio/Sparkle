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

#include "collision/collider.hpp"
#include "engine/collision_system3d.hpp"
#include "engine/constants.hpp"
#include "engine/entity.hpp"
#include "engine/spatial_query_services.hpp"
#include "engine/system_collection.hpp"
#include "geometry/ray.hpp"
#include "math/rect2d.hpp"
#include "system/services.hpp"

namespace spk
{
	namespace Light
	{
		class Contributor;
	}
	struct UpdateContext;

	class EngineHeadless : public SystemCollection
	{
	private:
		using SystemCollection::registerSystem;
		using SystemCollection::unregisterSystem;

		friend class Collider;
		friend class CollisionSystem3D;
		friend class RaycastService;
		friend class ShapeCastService;
		friend Services services(const EngineHeadless *engine);

		Geometry::BVH _collisionBVH;
		mutable CollisionSystem3D::FrameCache _collisionFrame;
		ColliderQueryService _colliderQueryService;
		IntersectionService _intersectionService;
		RaycastService _raycastService;
		ShapeCastService _shapeCastService;
		const Services _services;
		Entity _root;
		spk::Rect2D _geometry{};
		std::mutex _lightRegistrationMutex;
		std::uint64_t _lastLightRegistrationOrder = 0;
		Registry<Light::Contributor, EngineHeadless *>::OnEditionContract _lightAdditionContract;

	public:
		using Constants = EngineConstants;

		EngineHeadless();
		virtual ~EngineHeadless();

		void addEntity(Entity *entity);
		void removeEntity(Entity *entity);

		template <typename TSystemType, typename... TArgs>
			requires std::derived_from<TSystemType, System>
		TSystemType &addSystem(TArgs &&...args)
		{
			for (const auto &existing : systems())
			{
				if (typeid(*existing) == typeid(TSystemType))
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
