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
#include "engine/spatial_query_services.hpp"
#include "engine/entity.hpp"
#include "engine/system_collection.hpp"
#include "geometry/ray.hpp"
#include "math/rect2d.hpp"

namespace spk
{
	namespace Light
	{
		class Contributor;
	}
	struct UpdateContext;

	struct ServiceContainer;

	class EngineHeadless : public SystemCollection
	{
	private:
		using SystemCollection::registerSystem;
		using SystemCollection::unregisterSystem;

		friend class Collider;
		friend class RaycastService;
		friend class ShapeCastService;
		friend std::shared_ptr<const ServiceContainer> services(EngineHeadless *engine);


		// Outlives the root and its attachments during destruction.
		Geometry::BVH _collisionBVH;
		std::shared_ptr<RaycastService> _raycastService;
		std::shared_ptr<ShapeCastService> _shapeCastService;
		std::shared_ptr<const ServiceContainer> _services;
		Entity _root;
		spk::Rect2D _geometry{};
		std::mutex _lightRegistrationMutex;
		std::uint64_t _lastLightRegistrationOrder = 0;
		Registry<Light::Contributor, EngineHeadless *>::OnEditionContract _lightAdditionContract;

	public:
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

		// Includes inactive colliders. Queries expose only effectively active ones.
		[[nodiscard]] std::size_t registeredColliderCount() const noexcept
		{
			return _collisionBVH.size();
		}

		// Broad-phase candidates only, in unspecified order. Return false to
		// stop traversal; the result reports completion, not a collision.
		// Query only after originating ECS edits complete. Visitors must not
		// mutate the spatial index. External synchronization is required.
		template <typename TVisitor>
		bool queryColliders(const Geometry::AxisAlignedBox &bounds, TVisitor &&visitor) const
		{
			return queryColliders(bounds, Geometry::BVH::Filter{}, std::forward<TVisitor>(visitor));
		}

		template <typename TVisitor>
		bool queryColliders(const Geometry::AxisAlignedBox &bounds, const Geometry::BVH::Filter &filter, TVisitor &&visitor) const
		{
			return _collisionBVH.query(bounds, filter, [&](const Geometry::BVH::Leaf &leaf) {
				const auto &collider = static_cast<const Collider &>(leaf);
				return !collider.isEffectivelyActive() || std::invoke(visitor, collider);
			});
		}

		[[nodiscard]] std::optional<RaycastHit> raycast(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] bool raycastAny(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] std::vector<RaycastHit> raycastAll(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;

		// Reports unresolved candidates separately; an empty hits vector is not
		// a proven miss when unresolved is nonempty. One impact per shape pair.
		[[nodiscard]] ShapeCastReport shapeCastAll(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport shapeCastAll(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport shapeCast(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport shapeCast(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastAnyResult shapeCastAny(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastAnyResult shapeCastAny(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;

		[[nodiscard]] Entity &root() noexcept;
		[[nodiscard]] const Entity &root() const noexcept;

		void handleGeometryChange(const spk::Rect2D &geometry);
		[[nodiscard]] const spk::Rect2D &geometry() const noexcept;
		void updateState(UpdateContext &context);
	};
}
