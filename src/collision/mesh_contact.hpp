#pragma once

#include "collision/collision_geometry.hpp"
#include "collision/shape_cast.hpp"
#include "geometry/mesh_bvh.hpp"
#include "geometry/ray.hpp"
#include "math/matrix.hpp"

namespace spk::MeshContact
{
	struct RayHit
	{
		double distance;
		Vector3 normal;
	};

	[[nodiscard]] std::optional<RayHit> raycast(const CollisionGeometry::Shape &shape, const Matrix4x4 &matrix, const Geometry::Ray &ray);
	[[nodiscard]] Geometry::Mesh prepare(Geometry::Mesh mesh);
	[[nodiscard]] Geometry::Mesh prepare(Geometry::MeshBVH mesh);
	[[nodiscard]] bool hasGeometry(const CollisionGeometry::Shape &shape) noexcept;
	[[nodiscard]] Geometry::AxisAlignedBox worldBounds(const Geometry::AxisAlignedBox &box, const Matrix4x4 &matrix);
	[[nodiscard]] bool intersects(const CollisionGeometry::Shape &a, const Matrix4x4 &ma, const Geometry::AxisAlignedBox &ba, const CollisionGeometry::Shape &b, const Matrix4x4 &mb, const Geometry::AxisAlignedBox &bb);
}

namespace spk::ShapeCasting
{
	// Internal positive-only shortcut for exact similarity spheres. Other
	// shapes and tolerance-boundary cases retain the general contact path.
	[[nodiscard]] std::optional<Result> tryInitialSpherePenetration(const CollisionGeometry::Shape &a, const Matrix4x4 &ma, const CollisionGeometry::Shape &b, const Matrix4x4 &mb);
}
