#include "engine/spatial_query_services.hpp"

#include <algorithm>
#include <stdexcept>

#include "../collision/mesh_contact.hpp"

namespace spk
{
	bool IntersectionService::intersects(const Collider &a, const Collider &b) const
	{
		if (!a.hasGeometry() || !b.hasGeometry() || !a.boundingBox().overlaps(b.boundingBox()))
		{
			return false;
		}
		std::vector<Collider::ContactShape> first;
		std::vector<Collider::ContactShape> second;
		a._collectContactShapes(first);
		b._collectContactShapes(second);
		const auto isMesh = [](const Collider::ContactShape &shape) {
			return shape.shape && std::holds_alternative<Geometry::Mesh>(*shape.shape);
		};
		if (!std::ranges::all_of(first, isMesh) || !std::ranges::all_of(second, isMesh))
		{
			throw std::invalid_argument("Surface intersection requires mesh geometry");
		}
		for (const auto &source : first)
		{
			for (const auto &target : second)
			{
				if (source.bounds.overlaps(target.bounds) && MeshContact::intersects(std::get<Geometry::Mesh>(*source.shape), source.transform, source.bounds, std::get<Geometry::Mesh>(*target.shape), target.transform, target.bounds))
				{
					return true;
				}
			}
		}
		return false;
	}

	bool IntersectionService::any(const Collider &source, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		if (!source.hasGeometry())
		{
			return false;
		}
		return !_colliders.query(source.boundingBox(), filter, [&](const Collider &candidate) {
			return &candidate == &source || (excludedOwner != nullptr && candidate.owner() == excludedOwner) || !intersects(source, candidate);
		});
	}
}
