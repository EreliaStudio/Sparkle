#pragma once

#include <utility>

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
	[[nodiscard]] Geometry::Mesh prepare(Geometry::Mesh mesh);
	[[nodiscard]] Geometry::Mesh prepare(Geometry::MeshBVH mesh);
	[[nodiscard]] Geometry::AxisAlignedBox worldBounds(const Geometry::AxisAlignedBox &box, const Matrix4x4 &matrix);
	[[nodiscard]] bool intersects(const Geometry::Mesh &a, const Matrix4x4 &ma, const Geometry::AxisAlignedBox &ba, const Geometry::Mesh &b, const Matrix4x4 &mb, const Geometry::AxisAlignedBox &bb, std::optional<std::pair<std::size_t, std::size_t>> *hint = nullptr);
}
