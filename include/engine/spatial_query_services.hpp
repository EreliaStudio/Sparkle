#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "collision/collider.hpp"
#include "collision/shape_cast.hpp"
#include "geometry/ray.hpp"

namespace spk
{
	class EngineHeadless;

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

	class RaycastService final
	{
	private:
		friend class EngineHeadless;
		EngineHeadless *_engine;
		explicit RaycastService(EngineHeadless &engine) noexcept :
			_engine(&engine)
		{
		}
		[[nodiscard]] EngineHeadless &_requireEngine() const;
		bool _visitRayHits(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner, const std::function<bool(const RaycastHit &)> &visitor) const;

	public:
		RaycastService(const RaycastService &) = delete;
		RaycastService &operator=(const RaycastService &) = delete;
		[[nodiscard]] std::optional<RaycastHit> cast(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] bool any(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] std::vector<RaycastHit> all(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
	};

	class ShapeCastService final
	{
	private:
		friend class EngineHeadless;
		EngineHeadless *_engine;
		explicit ShapeCastService(EngineHeadless &engine) noexcept :
			_engine(&engine)
		{
		}
		[[nodiscard]] EngineHeadless &_requireEngine() const;
		void _validateContext(const Collider &collider) const;
		bool _visitShapeCasts(const std::vector<Collider::ContactShape> &moving, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner, const Collider *excludedCollider, const double &maximumTime, const std::function<bool(const ShapeCastHit &)> &visitor) const;

	public:
		ShapeCastService(const ShapeCastService &) = delete;
		ShapeCastService &operator=(const ShapeCastService &) = delete;
		[[nodiscard]] ShapeCastReport all(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport all(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport cast(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastReport cast(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastAnyResult any(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
		[[nodiscard]] ShapeCastAnyResult any(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter = {}, const Entity *excludedOwner = nullptr) const;
	};
}
