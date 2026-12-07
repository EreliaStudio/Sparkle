#pragma once

#include <utility>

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

	[[nodiscard]] std::optional<RayHit> raycast(const Geometry::Mesh &shape, const Matrix4x4 &matrix, const Geometry::Ray &ray);
	[[nodiscard]] std::optional<RayHit> raycast(const CollisionGeometry::Shape &shape, const Matrix4x4 &matrix, const Geometry::Ray &ray);
	[[nodiscard]] Geometry::Mesh prepare(Geometry::Mesh mesh);
	[[nodiscard]] Geometry::Mesh prepare(Geometry::MeshBVH mesh);
	[[nodiscard]] bool hasGeometry(const CollisionGeometry::Shape &shape) noexcept;
	[[nodiscard]] Geometry::AxisAlignedBox worldBounds(const Geometry::AxisAlignedBox &box, const Matrix4x4 &matrix);
	[[nodiscard]] bool intersects(const Geometry::Mesh &a, const Matrix4x4 &ma, const Geometry::AxisAlignedBox &ba, const Geometry::Mesh &b, const Matrix4x4 &mb, const Geometry::AxisAlignedBox &bb, std::optional<std::pair<std::size_t, std::size_t>> *hint = nullptr);
	[[nodiscard]] bool intersects(const CollisionGeometry::Shape &a, const Matrix4x4 &ma, const Geometry::AxisAlignedBox &ba, const CollisionGeometry::Shape &b, const Matrix4x4 &mb, const Geometry::AxisAlignedBox &bb, std::optional<std::pair<std::size_t, std::size_t>> *hint = nullptr);
}

namespace spk::ShapeCasting
{
	// Physics-only translation query. An empty optional means the ordinary
	// cast must be used. Nonblocking contacts are skipped per triangle,
	// not per mesh, so later impacts remain visible.
	[[nodiscard]] std::optional<Result> tryBlockingCapsuleMeshCast(const CollisionGeometry::Shape &moving, const Matrix4x4 &movingTransform, const CollisionGeometry::Shape &obstacle, const Matrix4x4 &obstacleTransform, const Point &displacement, const Geometry::AxisAlignedBox &movingBounds, const Geometry::AxisAlignedBox &obstacleBounds, double tangentialTolerance);

	// Internal positive-only shortcut for exact similarity spheres. Other
	// shapes and separated cases retain the general contact path.
	[[nodiscard]] std::optional<Result> tryInitialSphereContact(const CollisionGeometry::Shape &a, const Matrix4x4 &ma, const CollisionGeometry::Shape &b, const Matrix4x4 &mb);
}
