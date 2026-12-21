#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "geometry/ray.hpp"
#include "simulation/collision/collider.hpp"
#include "simulation/collision/shape_cast.hpp"

namespace spk
{
	class Simulation;
	struct SimulationRuntime;

	struct RaycastHit
	{
		CollisionParticipant participant;
		Vector3 point;
		Vector3 normal;
		double distance;
	};

	struct ShapeCastHit
	{
		CollisionParticipant moving;
		CollisionParticipant participant;
		ShapeCasting::Result geometry;
	};

	// cast/castMotion return at most one confirmed hit; unresolved candidates
	// may prevent certifying it as the earliest safe impact.
	struct ShapeCastReport
	{
		std::vector<ShapeCastHit> hits;
		std::vector<ShapeCastHit> unresolved;
	};

	enum class ShapeCastAnyResult
	{
		Miss,
		Hit,
		Indeterminate
	};

	class ColliderQueryService final
	{
	private:
		friend class Simulation;
		friend struct SimulationRuntime;
		const Geometry::BVH::Instance &_index;
		explicit ColliderQueryService(const Geometry::BVH::Instance &index) noexcept :
			_index(index)
		{
		}

	public:
		ColliderQueryService(const ColliderQueryService &) = delete;
		ColliderQueryService &operator=(const ColliderQueryService &) = delete;
		[[nodiscard]] std::size_t count() const;

		template <typename TVisitor>
		bool query(const Geometry::AxisAlignedBox &bounds, TVisitor &&visitor) const
		{
			return query(bounds, Collider::Filter{}, std::forward<TVisitor>(visitor));
		}

		template <typename TVisitor>
		bool query(const Geometry::AxisAlignedBox &bounds, const Collider::Filter &filter, TVisitor &&visitor) const
		{
			return _index.query(bounds, filter, [&](const Geometry::BVH::Leaf &leaf) {
				const auto &collider = static_cast<const Collider &>(leaf);
				return !collider.isEffectivelyActive() || std::invoke(visitor, collider);
			});
		}
	};

	class IntersectionService final
	{
	private:
		friend class Simulation;
		friend struct SimulationRuntime;
		const ColliderQueryService &_colliders;
		explicit IntersectionService(const ColliderQueryService &colliders) noexcept :
			_colliders(colliders)
		{
		}

	public:
		IntersectionService(const IntersectionService &) = delete;
		IntersectionService &operator=(const IntersectionService &) = delete;

		// Binary intersection of triangle surfaces.
		[[nodiscard]] bool intersects(const Collider &a, const Collider &b) const;
		[[nodiscard]] bool any(const Collider &source, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
	};

	class RaycastService final
	{
	private:
		friend class Simulation;
		friend struct SimulationRuntime;
		const Geometry::BVH::Instance &_index;
		explicit RaycastService(const Geometry::BVH::Instance &index) noexcept :
			_index(index)
		{
		}
		bool _visitRayHits(const Geometry::Ray &ray, const Collider::Filter &filter, const Entity *excludedOwner, const double &maximumDistance, const std::function<bool(const RaycastHit &)> &visitor) const;

	public:
		RaycastService(const RaycastService &) = delete;
		RaycastService &operator=(const RaycastService &) = delete;
		// Only front-facing triangle surfaces are hit, using world-space winding.
		[[nodiscard]] std::optional<RaycastHit> cast(const Geometry::Ray &ray, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] bool any(const Geometry::Ray &ray, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		// At most one (nearest) hit per mesh, sorted by distance.
		[[nodiscard]] std::vector<RaycastHit> all(const Geometry::Ray &ray, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
	};

	class ShapeCastService final
	{
	private:
		friend class Simulation;
		friend struct SimulationRuntime;
		Simulation &_engine;
		explicit ShapeCastService(Simulation &engine) noexcept :
			_engine(engine)
		{
		}
		void _validateContext(const Collider &collider) const;
		static bool _nearer(const ShapeCastHit &a, const ShapeCastHit &b);
		static void _sort(ShapeCastReport &report);
		bool _visitShapeCasts(const std::vector<Collider::ContactShape> &moving, const ShapeCasting::Point &displacement, const Collider::Filter &filter, const Entity *excludedOwner, const Collider *excludedCollider, const double &maximumTime, const std::function<bool(const ShapeCastHit &)> &visitor) const;

		bool _visitMotionCasts(const std::vector<Collider::ContactShape> &moving, const ShapeCasting::Motion &motion, const Collider::Filter &filter, const Entity *excludedOwner, const Collider *excludedCollider, const std::function<bool(const ShapeCastHit &)> &visitor) const;

	public:
		ShapeCastService(const ShapeCastService &) = delete;
		ShapeCastService &operator=(const ShapeCastService &) = delete;
		// Collider overloads exclude only the source collider. Pass its owner
		// explicitly to exclude its sibling colliders as well.
		[[nodiscard]] ShapeCastReport allMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport allMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport castMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport castMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastAnyResult anyMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastAnyResult anyMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport all(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport all(const Collider &collider, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport cast(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport cast(const Collider &collider, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastAnyResult any(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastAnyResult any(const Collider &collider, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
	};
}
