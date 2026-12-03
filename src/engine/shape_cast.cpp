#include "engine/engine_headless.hpp"

#include <algorithm>
#include <tuple>

namespace spk
{
	EngineHeadless &ShapeCastService::_requireEngine() const
	{
		if (_engine == nullptr)
		{
			throw std::logic_error("Engine service is no longer attached to a live engine");
		}
		return *_engine;
	}

	void ShapeCastService::_validateContext(const Collider &collider) const
	{
		const auto &engine = _requireEngine();
		if (collider.context() != nullptr && collider.context() != &engine)
		{
			throw std::invalid_argument("Collider belongs to a different engine");
		}
	}

	namespace
	{
		bool nearer(const ShapeCastHit &a, const ShapeCastHit &b)
		{
			return std::tie(a.geometry.time, a.participant.colliderId, a.participant.elementId, a.participant.geometryIndex, a.moving.elementId, a.moving.geometryIndex) < std::tie(b.geometry.time, b.participant.colliderId, b.participant.elementId, b.participant.geometryIndex, b.moving.elementId, b.moving.geometryIndex);
		}

		void append(ShapeCastReport &report, const ShapeCastHit &hit)
		{
			if (hit.geometry.hit())
			{
				report.hits.push_back(hit);
			}
			else
			{
				report.unresolved.push_back(hit);
			}
		}

		void sort(ShapeCastReport &report)
		{
			std::sort(report.hits.begin(), report.hits.end(), nearer);
			std::sort(report.unresolved.begin(), report.unresolved.end(), nearer);
		}
	}

	bool ShapeCastService::_visitShapeCasts(const std::vector<Collider::ContactShape> &moving, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner, const Collider *excludedCollider, const double &maximumTime, const std::function<bool(const ShapeCastHit &)> &visitor) const
	{
		std::vector<Collider::ContactShape> obstacles;
		for (const auto &source : moving)
		{
			const auto swept = ShapeCasting::sweptBounds(source.bounds, displacement * ShapeCasting::Point{maximumTime, maximumTime, maximumTime});
			const auto visitCandidate = [&](const Collider &candidate) {
				if (&candidate == excludedCollider || (excludedOwner != nullptr && candidate.owner() == excludedOwner))
				{
					return true;
				}
				obstacles.clear();
				candidate._collectContactShapes(obstacles);
				for (const auto &target : obstacles)
				{
					if (!ShapeCasting::sweptBounds(source.bounds, displacement * ShapeCasting::Point{maximumTime, maximumTime, maximumTime}).overlaps(target.bounds))
					{
						continue;
					}
					const auto result = source.shape && target.shape ? ShapeCasting::cast(*source.shape, source.transform, *target.shape, target.transform, displacement) : ShapeCasting::Result{.status = ShapeCasting::Status::Unsupported};
					if (result.status != ShapeCasting::Status::Miss && !visitor({source.participant, target.participant, result}))
					{
						return false;
					}
				}
				return true;
			};
			if (!_requireEngine()._colliderQueryService->query(swept, filter, visitCandidate))
			{
				return false;
			}
		}
		return true;
	}

	ShapeCastReport ShapeCastService::all(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		static_cast<void>(_requireEngine());
		ShapeCastReport report;
		_visitShapeCasts({{{}, ShapeCasting::bounds(shape, transform), shape, transform}}, displacement, filter, excludedOwner, nullptr, 1.0, [&](const ShapeCastHit &hit) {
			append(report, hit);
			return true;
		});
		sort(report);
		return report;
	}

	ShapeCastReport ShapeCastService::all(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		_validateContext(collider);
		ShapeCastReport report;
		std::vector<Collider::ContactShape> shapes;
		if (collider.hasGeometry())
		{
			collider._collectContactShapes(shapes);
		}
		_visitShapeCasts(shapes, displacement, filter, excludedOwner, &collider, 1.0, [&](const ShapeCastHit &hit) {
			append(report, hit);
			return true;
		});
		sort(report);
		return report;
	}

	ShapeCastReport ShapeCastService::cast(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		static_cast<void>(_requireEngine());
		ShapeCastReport report;
		double maximumTime = 1;
		_visitShapeCasts({{{}, ShapeCasting::bounds(shape, transform), shape, transform}}, displacement, filter, excludedOwner, nullptr, maximumTime, [&](const ShapeCastHit &hit) {
			if (!hit.geometry.hit())
			{
				report.unresolved.push_back(hit);
			}
			else if (report.hits.empty() || nearer(hit, report.hits.front()))
			{
				report.hits.assign(1, hit);
				maximumTime = hit.geometry.time;
			}
			return true;
		});
		sort(report);
		return report;
	}

	ShapeCastReport ShapeCastService::cast(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		_validateContext(collider);
		ShapeCastReport report;
		std::vector<Collider::ContactShape> shapes;
		if (collider.hasGeometry())
		{
			collider._collectContactShapes(shapes);
		}
		double maximumTime = 1;
		_visitShapeCasts(shapes, displacement, filter, excludedOwner, &collider, maximumTime, [&](const ShapeCastHit &hit) {
			if (!hit.geometry.hit())
			{
				report.unresolved.push_back(hit);
			}
			else if (report.hits.empty() || nearer(hit, report.hits.front()))
			{
				report.hits.assign(1, hit);
				maximumTime = hit.geometry.time;
			}
			return true;
		});
		sort(report);
		return report;
	}

	ShapeCastAnyResult ShapeCastService::any(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		static_cast<void>(_requireEngine());
		auto result = ShapeCastAnyResult::Miss;
		_visitShapeCasts({{{}, ShapeCasting::bounds(shape, transform), shape, transform}}, displacement, filter, excludedOwner, nullptr, 1.0, [&](const ShapeCastHit &hit) {
			result = hit.geometry.hit() ? ShapeCastAnyResult::Hit : ShapeCastAnyResult::Indeterminate;
			return !hit.geometry.hit();
		});
		return result;
	}

	ShapeCastAnyResult ShapeCastService::any(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		_validateContext(collider);
		std::vector<Collider::ContactShape> shapes;
		if (collider.hasGeometry())
		{
			collider._collectContactShapes(shapes);
		}
		auto result = ShapeCastAnyResult::Miss;
		_visitShapeCasts(shapes, displacement, filter, excludedOwner, &collider, 1.0, [&](const ShapeCastHit &hit) {
			result = hit.geometry.hit() ? ShapeCastAnyResult::Hit : ShapeCastAnyResult::Indeterminate;
			return !hit.geometry.hit();
		});
		return result;
	}
}
