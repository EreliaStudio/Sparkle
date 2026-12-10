#include "engine/engine_headless.hpp"

#include <algorithm>
#include <tuple>

namespace spk
{
	namespace
	{
		bool motionNearer(const ShapeCastHit &a, const ShapeCastHit &b)
		{
			return std::tie(a.geometry.time, a.participant.colliderId, a.participant.elementId, a.participant.geometryIndex, a.moving.elementId, a.moving.geometryIndex) < std::tie(b.geometry.time, b.participant.colliderId, b.participant.elementId, b.participant.geometryIndex, b.moving.elementId, b.moving.geometryIndex);
		}

		void sortMotion(ShapeCastReport &report)
		{
			std::sort(report.hits.begin(), report.hits.end(), motionNearer);
			std::sort(report.unresolved.begin(), report.unresolved.end(), motionNearer);
		}

		ShapeCastReport nearestMotion(ShapeCastReport report)
		{
			if (report.hits.size() > 1)
			{
				report.hits.resize(1);
			}
			return report;
		}
	}

	bool ShapeCastService::_visitMotionCasts(const std::vector<Collider::ContactShape> &moving, const ShapeCasting::Motion &motion, const Geometry::BVH::Filter &filter, const Entity *excludedOwner, const Collider *excludedCollider, const std::function<bool(const ShapeCastHit &)> &visitor) const
	{
		std::vector<Collider::ContactShape> obstacles;
		for (const auto &source : moving)
		{
			const auto swept = ShapeCasting::motionBounds(source.bounds, motion);
			const auto visitCandidate = [&](const Collider &candidate) {
				if (&candidate == excludedCollider || (excludedOwner != nullptr && candidate.owner() == excludedOwner))
				{
					return true;
				}
				obstacles.clear();
				candidate._collectContactShapes(obstacles);
				for (const auto &target : obstacles)
				{
					if (!swept.overlaps(target.bounds))
					{
						continue;
					}
					const auto result = source.shape && target.shape ? ShapeCasting::castMotion(*source.shape, source.transform, *target.shape, target.transform, motion) : ShapeCasting::Result{.status = ShapeCasting::Status::Unsupported};
					if (result.status != ShapeCasting::Status::Miss && !visitor({source.participant, target.participant, result}))
					{
						return false;
					}
				}
				return true;
			};
			if (!_engine._colliderQueryService.query(swept, filter, visitCandidate))
			{
				return false;
			}
		}
		return true;
	}

	ShapeCastReport ShapeCastService::allMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		ShapeCastReport report;
		_visitMotionCasts({{{}, ShapeCasting::bounds(shape, transform), shape, transform}}, motion, filter, excludedOwner, nullptr, [&](const ShapeCastHit &hit) {
			(hit.geometry.hit() ? report.hits : report.unresolved).push_back(hit);
			return true;
		});
		sortMotion(report);
		return report;
	}

	ShapeCastReport ShapeCastService::allMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		_validateContext(collider);
		ShapeCastReport report;
		std::vector<Collider::ContactShape> shapes;
		if (collider.hasGeometry())
		{
			collider._collectContactShapes(shapes);
		}
		_visitMotionCasts(shapes, motion, filter, excludedOwner, &collider, [&](const ShapeCastHit &hit) {
			(hit.geometry.hit() ? report.hits : report.unresolved).push_back(hit);
			return true;
		});
		sortMotion(report);
		return report;
	}

	ShapeCastReport ShapeCastService::castMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return nearestMotion(allMotion(shape, transform, motion, filter, excludedOwner));
	}

	ShapeCastReport ShapeCastService::castMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return nearestMotion(allMotion(collider, motion, filter, excludedOwner));
	}

	ShapeCastAnyResult ShapeCastService::anyMotion(const Geometry::Mesh &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		auto result = ShapeCastAnyResult::Miss;
		_visitMotionCasts({{{}, ShapeCasting::bounds(shape, transform), shape, transform}}, motion, filter, excludedOwner, nullptr, [&](const ShapeCastHit &hit) {
			result = hit.geometry.hit() ? ShapeCastAnyResult::Hit : ShapeCastAnyResult::Indeterminate;
			return !hit.geometry.hit();
		});
		return result;
	}

	ShapeCastAnyResult ShapeCastService::anyMotion(const Collider &collider, const ShapeCasting::Motion &motion, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		_validateContext(collider);
		std::vector<Collider::ContactShape> shapes;
		if (collider.hasGeometry())
		{
			collider._collectContactShapes(shapes);
		}
		auto result = ShapeCastAnyResult::Miss;
		_visitMotionCasts(shapes, motion, filter, excludedOwner, &collider, [&](const ShapeCastHit &hit) {
			result = hit.geometry.hit() ? ShapeCastAnyResult::Hit : ShapeCastAnyResult::Indeterminate;
			return !hit.geometry.hit();
		});
		return result;
	}
}
