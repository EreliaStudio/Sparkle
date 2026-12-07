#pragma once

#include <optional>

#include "collision/collision_geometry.hpp"
#include "geometry/axis_aligned_box.hpp"
#include "math/matrix.hpp"

namespace spk::ShapeCasting
{
	using Point = TVector3<double>;

	enum class Status
	{
		Miss,
		Impact,
		InitialContact,
		InitialOverlap,
		Unsupported,
		NonConvergent
	};

	// World-space rigid motion of the initial affine shape.
	// The rotation vector is axis * signed angle in radians, not Euler angles.
	// At time t, a point p becomes pivot + R(t)(p - pivot) + translation * t.
	struct Motion
	{
		Point translation{};
		Point rotation{};
		Point pivot{};
	};

	struct Witness
	{
		Point moving;
		Point obstacle;
	};

	struct Distance
	{
		// Bounds on the Euclidean separation; meaningful when converged.
		double lower = 0;
		double upper = 0;
		Witness witness{};
		Point separatingNormal{};
		bool converged = false;
	};

	struct Result
	{
		Status status = Status::Miss;
		double time = 0;
		double distance = 0;
		// World translation of the moving geometry's original reference frame.
		Point translation{};
		std::optional<Witness> witness;
		// From obstacle toward moving shape. Absent when not reliably defined.
		std::optional<Point> normal;
		// Present when a penetration solution is available. Mesh surfaces do not
		// expose a global solid penetration depth.
		std::optional<double> penetrationDepth;

		[[nodiscard]] bool hit() const noexcept
		{
			return status == Status::Impact || status == Status::InitialContact || status == Status::InitialOverlap;
		}
	};

	// Rotation-aware queries use distinct names to preserve calls with {}.
	[[nodiscard]] Matrix4x4 transformAt(const Matrix4x4 &initial, const Motion &motion, double time);
	[[nodiscard]] Geometry::AxisAlignedBox motionBounds(const Geometry::AxisAlignedBox &initial, const Motion &motion);
	[[nodiscard]] Result castMotion(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Motion &motion);
	[[nodiscard]] Result castMotion(const CollisionGeometry::Shape &moving, const Matrix4x4 &movingTransform, const CollisionGeometry::Shape &obstacle, const Matrix4x4 &obstacleTransform, const Motion &motion);

	// Meshes are triangle surfaces, not implicit solid volumes. Mesh distance
	// is currently unsupported.
	[[nodiscard]] Geometry::AxisAlignedBox bounds(const Geometry::Mesh &shape, const Matrix4x4 &transform);
	[[nodiscard]] Geometry::AxisAlignedBox bounds(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform);
	[[nodiscard]] Geometry::AxisAlignedBox sweptBounds(const Geometry::AxisAlignedBox &initial, const Point &displacement);
	// Empty optional means unsupported mesh distance. A nonconverged distance
	// is not evidence of separation. Witnesses need not be unique.
	[[nodiscard]] std::optional<Distance> distance(const CollisionGeometry::Shape &moving, const Matrix4x4 &movingTransform, const CollisionGeometry::Shape &obstacle, const Matrix4x4 &obstacleTransform);
	// Fixed orientation and scale; finite translation only. Contact is within
	// a world-space numerical tolerance, not a symbolic intersection proof.
	[[nodiscard]] Result cast(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Point &displacement);
	[[nodiscard]] Result cast(const CollisionGeometry::Shape &moving, const Matrix4x4 &movingTransform, const CollisionGeometry::Shape &obstacle, const Matrix4x4 &obstacleTransform, const Point &displacement);
}
