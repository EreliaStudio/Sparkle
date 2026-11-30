#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

#include "geometry/contact.hpp"

namespace spk::Geometry
{
	namespace BoundsAlgorithm
	{
		[[nodiscard]] inline bool finite(const Vector &value)
		{
			return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
		}

		[[nodiscard]] inline std::optional<AxisAlignedBox> expanded(const Vector &minimum, const Vector &maximum, const Vector &extent)
		{
			const auto low = minimum - extent;
			const auto high = maximum + extent;
			if (!finite(low) || !finite(high) || low.x > high.x || low.y > high.y || low.z > high.z)
			{
				return std::nullopt;
			}
			return AxisAlignedBox{low, high};
		}

		[[nodiscard]] inline std::optional<AxisAlignedBox> bounds(const Sphere &sphere)
		{
			if (!finite(sphere.center) || !std::isfinite(sphere.radius) || sphere.radius <= 0.0)
			{
				return std::nullopt;
			}
			return expanded(sphere.center, sphere.center, {sphere.radius, sphere.radius, sphere.radius});
		}

		[[nodiscard]] inline std::optional<AxisAlignedBox> bounds(const Capsule &capsule)
		{
			if (!finite(capsule.spine.start) || !finite(capsule.spine.end) || !std::isfinite(capsule.radius) || capsule.radius <= 0.0)
			{
				return std::nullopt;
			}
			const auto &a = capsule.spine.start;
			const auto &b = capsule.spine.end;
			return expanded({std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}, {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}, {capsule.radius, capsule.radius, capsule.radius});
		}

		[[nodiscard]] inline std::optional<AxisAlignedBox> bounds(const OrientedBox &box)
		{
			if (!finite(box.center) || !finite(box.halfExtents) || box.halfExtents.x <= 0.0 || box.halfExtents.y <= 0.0 || box.halfExtents.z <= 0.0)
			{
				return std::nullopt;
			}
			for (const auto &axis : box.axis)
			{
				if (!finite(axis) || std::abs(std::hypot(axis.x, axis.y, axis.z) - 1.0) > 1e-8)
				{
					return std::nullopt;
				}
			}
			if (std::abs(box.axis[0].dot(box.axis[1])) > 1e-8 || std::abs(box.axis[0].dot(box.axis[2])) > 1e-8 || std::abs(box.axis[1].dot(box.axis[2])) > 1e-8)
			{
				return std::nullopt;
			}
			const Vector extent{
				std::abs(box.axis[0].x) * box.halfExtents.x + std::abs(box.axis[1].x) * box.halfExtents.y + std::abs(box.axis[2].x) * box.halfExtents.z,
				std::abs(box.axis[0].y) * box.halfExtents.x + std::abs(box.axis[1].y) * box.halfExtents.y + std::abs(box.axis[2].y) * box.halfExtents.z,
				std::abs(box.axis[0].z) * box.halfExtents.x + std::abs(box.axis[1].z) * box.halfExtents.y + std::abs(box.axis[2].z) * box.halfExtents.z};
			return expanded(box.center, box.center, extent);
		}

		[[nodiscard]] inline std::optional<AxisAlignedBox> bounds(const Ray &ray)
		{
			const auto &a = ray.origin();
			const auto b = ray.pointAt(ray.distance());
			if (!finite(b))
			{
				return std::nullopt;
			}
			return AxisAlignedBox{{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}, {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}};
		}
	}
}
