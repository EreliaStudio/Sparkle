#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <typeinfo>
#include <utility>

#include "collision/collider.hpp"
#include "engine/entity.hpp"
#include "engine/system_collection.hpp"
#include "math/rect2d.hpp"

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

		// Outlives the root and its attachments during destruction.
		Geometry::Detail::BVH _collisionBVH;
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
			return queryColliders(bounds, CollisionFilter{}, std::forward<TVisitor>(visitor));
		}

		template <typename TVisitor>
		bool queryColliders(const Geometry::AxisAlignedBox &bounds, const CollisionFilter &filter, TVisitor &&visitor) const
		{
			return _collisionBVH.query(bounds, {filter.layers, filter.tags}, [&](const Geometry::Detail::BVH::Leaf &leaf) {
				const auto &collider = static_cast<const Collider &>(leaf);
				return !collider.isEffectivelyActive() || std::invoke(visitor, collider);
			});
		}

		[[nodiscard]] Entity &root() noexcept;
		[[nodiscard]] const Entity &root() const noexcept;

		void handleGeometryChange(const spk::Rect2D &geometry);
		[[nodiscard]] const spk::Rect2D &geometry() const noexcept;
		void updateState(UpdateContext &context);
	};
}
