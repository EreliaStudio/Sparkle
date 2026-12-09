#pragma once

#include <array>
#include <functional>
#include <limits>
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

	[[nodiscard]] std::optional<RayHit> raycast(const Geometry::Mesh &shape, const Matrix4x4 &matrix, const Geometry::Ray &ray, double maximumDistance = (std::numeric_limits<double>::max)());
	[[nodiscard]] Geometry::Mesh prepare(Geometry::Mesh mesh);
	[[nodiscard]] Geometry::Mesh prepare(Geometry::MeshBVH mesh);
	[[nodiscard]] Geometry::AxisAlignedBox worldBounds(const Geometry::AxisAlignedBox &box, const Matrix4x4 &matrix);
	[[nodiscard]] bool intersects(const Geometry::Mesh &a, const Matrix4x4 &ma, const Geometry::AxisAlignedBox &ba, const Geometry::Mesh &b, const Matrix4x4 &mb, const Geometry::AxisAlignedBox &bb, std::optional<std::pair<std::size_t, std::size_t>> *hint = nullptr);
	// Numerical resting contact, distinct from strict surface intersection.
	[[nodiscard]] Geometry::AxisAlignedBox contactBounds(const Geometry::AxisAlignedBox &box);
	[[nodiscard]] bool touches(const Geometry::Mesh &a, const Matrix4x4 &ma, const Geometry::AxisAlignedBox &ba, const Geometry::Mesh &b, const Matrix4x4 &mb, const Geometry::AxisAlignedBox &bb, std::optional<std::pair<std::size_t, std::size_t>> *hint = nullptr);
	[[nodiscard]] bool hasSeparationDepth(const Geometry::AxisAlignedBox &a, const Geometry::AxisAlignedBox &b);
	[[nodiscard]] std::optional<ShapeCasting::Point> separation(const Geometry::Mesh &a, const Matrix4x4 &ma, const Geometry::AxisAlignedBox &ba, const Geometry::Mesh &b, const Matrix4x4 &mb, const Geometry::AxisAlignedBox &bb, const ShapeCasting::Point &preferredDirection = {});
	[[nodiscard]] ShapeCasting::Result castSurface(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::AxisAlignedBox &movingBounds, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Geometry::AxisAlignedBox &obstacleBounds, const ShapeCasting::Point &displacement);
	// Downward traversal queries classify the actual supporting triangle
	// separately from the edge/vertex SAT axis used to stop the sweep.
	enum class SupportMode
	{
		None,
		Ground,
		StepLanding,
		// Eligibility only: find a reachable support plane, excluding rounded
		// edge contacts. Never use this mode to certify a collision-free path.
		FullSupport
	};
	[[nodiscard]] ShapeCasting::Result castBlocking(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::AxisAlignedBox &movingBounds, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Geometry::AxisAlignedBox &obstacleBounds, const ShapeCasting::Point &displacement, bool surfacePlanes = false, SupportMode supportMode = SupportMode::None);
	using WorldTriangle = std::array<ShapeCasting::Point, 3>;
	void visitMotionPairs(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const ShapeCasting::Motion &motion, const std::function<bool(const WorldTriangle &, const WorldTriangle &)> &visitor);
}
