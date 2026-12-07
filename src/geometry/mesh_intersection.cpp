#include "geometry/mesh_intersection.hpp"

#include "../collision/mesh_contact.hpp"
#include "collision/shape_cast.hpp"

namespace spk::Geometry
{
	bool intersects(const Mesh &a, const Matrix4x4 &aTransform, const Mesh &b, const Matrix4x4 &bTransform)
	{
		if (a.indexCount() == 0 || b.indexCount() == 0)
		{
			return false;
		}
		const auto aBounds = ShapeCasting::bounds(a, aTransform);
		const auto bBounds = ShapeCasting::bounds(b, bTransform);
		if (!aBounds.overlaps(bBounds))
		{
			return false;
		}
		return MeshContact::intersects(MeshContact::prepare(a), aTransform, aBounds, MeshContact::prepare(b), bTransform, bBounds);
	}
}
