#pragma once

#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>

#include "geometry/axis_aligned_box.hpp"
#include "math/matrix.hpp"

namespace spk::PrimitiveBounds
{
	[[nodiscard]] inline bool finite(const Vector3 &value) noexcept
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}

	[[nodiscard]] inline float outward(double value, bool upper)
	{
		constexpr double limit = (std::numeric_limits<float>::max)();
		if (!std::isfinite(value) || value < -limit || value > limit)
		{
			throw std::invalid_argument("Primitive collider bounds exceed the finite world coordinate range");
		}
		const float rounded = static_cast<float>(value);
		if ((upper && rounded < value) || (!upper && rounded > value))
		{
			return std::nextafter(rounded, upper ? std::numeric_limits<float>::infinity() : -std::numeric_limits<float>::infinity());
		}
		return rounded;
	}

	template <typename TExtent>
	[[nodiscard]] Geometry::AxisAlignedBox worldBounds(const Matrix4x4 &matrix, const Vector3 &center, TExtent &&extent)
	{
		const auto coordinate = [&](std::size_t row, bool upper) {
			const double transformedCenter = static_cast<double>(matrix[0][row]) * center.x +
											 static_cast<double>(matrix[1][row]) * center.y +
											 static_cast<double>(matrix[2][row]) * center.z +
											 matrix[3][row];
			const double halfExtent = extent(row);
			return outward(transformedCenter + (upper ? halfExtent : -halfExtent), upper);
		};
		return {
			{coordinate(0, false), coordinate(1, false), coordinate(2, false)},
			{coordinate(0, true), coordinate(1, true), coordinate(2, true)}};
	}

	[[nodiscard]] inline Geometry::AxisAlignedBox box(const Matrix4x4 &matrix, const Vector3 &center, const Vector3 &size)
	{
		return worldBounds(matrix, center, [&](std::size_t row) {
			return std::abs(matrix[0][row]) * (static_cast<double>(size.x) * 0.5) +
				   std::abs(matrix[1][row]) * (static_cast<double>(size.y) * 0.5) +
				   std::abs(matrix[2][row]) * (static_cast<double>(size.z) * 0.5);
		});
	}

	[[nodiscard]] inline double rowLength(const Matrix4x4 &matrix, std::size_t row)
	{
		const double x = matrix[0][row], y = matrix[1][row], z = matrix[2][row];
		// Axis-aligned transforms have at most one nonzero entry per
		// row. Preserve the robust hypot path for all other transforms.
		if (x == 0 && y == 0)
		{
			return std::abs(z);
		}
		if (x == 0 && z == 0)
		{
			return std::abs(y);
		}
		if (y == 0 && z == 0)
		{
			return std::abs(x);
		}
		return std::hypot(x, y, z);
	}

	[[nodiscard]] inline Geometry::AxisAlignedBox sphere(const Matrix4x4 &matrix, const Vector3 &center, float radius)
	{
		return worldBounds(matrix, center, [&](std::size_t row) {
			return radius * rowLength(matrix, row);
		});
	}

	[[nodiscard]] inline Geometry::AxisAlignedBox capsule(const Matrix4x4 &matrix, const Vector3 &center, float radius, float halfSegmentLength)
	{
		return worldBounds(matrix, center, [&](std::size_t row) {
			return radius * rowLength(matrix, row) +
				   halfSegmentLength * std::abs(static_cast<double>(matrix[1][row]));
		});
	}
}
