#include "engine/engine_headless.hpp"

#include "../collision/mesh_contact.hpp"

#include <algorithm>
#include <tuple>

namespace spk
{
	EngineHeadless &RaycastService::_requireEngine() const
	{
		if (_engine == nullptr)
		{
			throw std::logic_error("Engine service is no longer attached to a live engine");
		}
		return *_engine;
	}

	bool RaycastService::_visitRayHits(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner, const std::function<bool(const RaycastHit &)> &visitor) const
	{
		return _requireEngine()._collisionBVH.queryRay(ray, filter, [&](const Geometry::BVH::Leaf &leaf) {
			const auto &collider = static_cast<const Collider &>(leaf);
			if (!collider.isEffectivelyActive() || (excludedOwner != nullptr && collider.owner() == excludedOwner))
			{
				return true;
			}
			std::vector<Collider::ContactShape> shapes;
			collider._collectContactShapes(shapes);
			for (const auto &shape : shapes)
			{
				if (shape.shape && ray.intersect(shape.bounds, ray.length()))
				{
					const auto hit = MeshContact::raycast(*shape.shape, shape.transform, ray);
					if (hit && !visitor({shape.participant, ray.pointAt(hit->distance), hit->normal, hit->distance}))
					{
						return false;
					}
				}
			}
			return true;
		});
	}

	namespace
	{
		bool nearer(const RaycastHit &a, const RaycastHit &b)
		{
			return std::tie(a.distance, a.participant.colliderId, a.participant.elementId, a.participant.geometryIndex) < std::tie(b.distance, b.participant.colliderId, b.participant.elementId, b.participant.geometryIndex);
		}
	}

	std::optional<RaycastHit> RaycastService::cast(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		std::optional<RaycastHit> result;
		_visitRayHits(ray, filter, excludedOwner, [&](const RaycastHit &hit) {
			if (!result || nearer(hit, *result))
			{
				result = hit;
			}
			return true;
		});
		return result;
	}

	bool RaycastService::any(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return !_visitRayHits(ray, filter, excludedOwner, [](const RaycastHit &) {
			return false;
		});
	}

	std::vector<RaycastHit> RaycastService::all(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		std::vector<RaycastHit> result;
		_visitRayHits(ray, filter, excludedOwner, [&](const RaycastHit &hit) {
			result.push_back(hit);
			return true;
		});
		std::sort(result.begin(), result.end(), nearer);
		return result;
	}

}
