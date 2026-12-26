#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "core/geometry/ray.hpp"
#include "engine/collision/collider.hpp"
#include "engine/collision/shape_cast.hpp"

namespace spk
{
	class Simulation;
	struct SimulationRuntime;

	class ColliderBroadPhaseService final
	{
	private:
		friend class Simulation;
		friend struct SimulationRuntime;
		const Geometry::BVH::Instance &_index;
		explicit ColliderBroadPhaseService(const Geometry::BVH::Instance &index) noexcept :
			_index(index)
		{
		}

	public:
		ColliderBroadPhaseService(const ColliderBroadPhaseService &) = delete;
		ColliderBroadPhaseService &operator=(const ColliderBroadPhaseService &) = delete;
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
		const ColliderBroadPhaseService &_colliders;
		explicit IntersectionService(const ColliderBroadPhaseService &colliders) noexcept :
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
	public:
		struct Hit
		{
			CollisionParticipant participant;
			Vector3 point;
			Vector3 normal;
			double distance;
		};

	private:
		friend class Simulation;
		friend struct SimulationRuntime;
		const Geometry::BVH::Instance &_index;
		explicit RaycastService(const Geometry::BVH::Instance &index) noexcept :
			_index(index)
		{
		}
		bool _visitRayHits(const Geometry::Ray &ray, const Collider::Filter &filter, const Entity *excludedOwner, const double &maximumDistance, const std::function<bool(const Hit &)> &visitor) const;

	public:
		RaycastService(const RaycastService &) = delete;
		RaycastService &operator=(const RaycastService &) = delete;
		// Only front-facing triangle surfaces are hit, using world-space winding.
		[[nodiscard]] std::optional<Hit> cast(const Geometry::Ray &ray, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] bool any(const Geometry::Ray &ray, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		// At most one (nearest) hit per mesh, sorted by distance.
		[[nodiscard]] std::vector<Hit> all(const Geometry::Ray &ray, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
	};

	using RaycastHit = RaycastService::Hit;

	class ShapeCastService final
	{
	public:
		struct Hit
		{
			CollisionParticipant moving;
			CollisionParticipant participant;
			ShapeCasting::Result geometry;
		};

		// cast/castMotion return at most one confirmed hit; unresolved candidates
		// may prevent certifying it as the earliest safe impact.
		struct Report
		{
			std::vector<Hit> hits;
			std::vector<Hit> unresolved;
		};

		enum class AnyResult
		{
			Miss,
			Hit,
			Indeterminate
		};

	private:
		friend class Simulation;
		friend struct SimulationRuntime;
		const ColliderBroadPhaseService &_colliders;
		const Simulation *_context;
		explicit ShapeCastService(const ColliderBroadPhaseService &colliders, const Simulation &context) noexcept :
			_colliders(colliders),
			_context(&context)
		{
		}
		void _validateContext(const Collider &collider) const;
		static bool _nearer(const Hit &a, const Hit &b);
		static void _sort(Report &report);
		bool _visitShapeCasts(const std::vector<Collider::ContactShape> &moving, const ShapeCasting::Point &displacement, const Collider::Filter &filter, const Entity *excludedOwner, const Collider *excludedCollider, const double &maximumTime, const std::function<bool(const Hit &)> &visitor) const;

		bool _visitMotionCasts(const std::vector<Collider::ContactShape> &moving, const ShapeCasting::Motion &motion, const Collider::Filter &filter, const Entity *excludedOwner, const Collider *excludedCollider, const std::function<bool(const Hit &)> &visitor) const;

	public:
		ShapeCastService(const ShapeCastService &) = delete;
		ShapeCastService &operator=(const ShapeCastService &) = delete;
		// Collider overloads exclude only the source collider. Pass its owner
		// explicitly to exclude its sibling colliders as well.
		[[nodiscard]] Report allMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] Report allMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] Report castMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] Report castMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] AnyResult anyMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] AnyResult anyMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] Report all(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] Report all(const Collider &collider, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] Report cast(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] Report cast(const Collider &collider, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] AnyResult any(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] AnyResult any(const Collider &collider, const ShapeCasting::Point &displacement, const Collider::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
	};

	using ShapeCastHit = ShapeCastService::Hit;
	using ShapeCastReport = ShapeCastService::Report;
	using ShapeCastAnyResult = ShapeCastService::AnyResult;
}
