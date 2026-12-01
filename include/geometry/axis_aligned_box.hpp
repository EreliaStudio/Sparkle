#pragma once

#include <algorithm>
#include <cmath>

#include "math/vector3.hpp"

namespace spk::Geometry
{
	struct AxisAlignedBox
	{
		Vector3 minimum{};
		Vector3 maximum{};

		[[nodiscard]] bool isValid() const noexcept
		{
			return std::isfinite(minimum.x) && std::isfinite(minimum.y) && std::isfinite(minimum.z) &&
				   std::isfinite(maximum.x) && std::isfinite(maximum.y) && std::isfinite(maximum.z) &&
				   minimum.x <= maximum.x && minimum.y <= maximum.y && minimum.z <= maximum.z;
		}

		[[nodiscard]] bool overlaps(const AxisAlignedBox &other) const noexcept
		{
			return minimum.x <= other.maximum.x && maximum.x >= other.minimum.x &&
				   minimum.y <= other.maximum.y && maximum.y >= other.minimum.y &&
				   minimum.z <= other.maximum.z && maximum.z >= other.minimum.z;
		}

		[[nodiscard]] bool contains(const AxisAlignedBox &other) const noexcept
		{
			return minimum.x <= other.minimum.x && maximum.x >= other.maximum.x &&
				   minimum.y <= other.minimum.y && maximum.y >= other.maximum.y &&
				   minimum.z <= other.minimum.z && maximum.z >= other.maximum.z;
		}

		[[nodiscard]] AxisAlignedBox merged(const AxisAlignedBox &other) const noexcept
		{
			return {
				{(std::min)(minimum.x, other.minimum.x), (std::min)(minimum.y, other.minimum.y), (std::min)(minimum.z, other.minimum.z)},
				{(std::max)(maximum.x, other.maximum.x), (std::max)(maximum.y, other.maximum.y), (std::max)(maximum.z, other.maximum.z)}};
		}

		[[nodiscard]] double surfaceArea() const noexcept
		{
			const double x = static_cast<double>(maximum.x) - minimum.x;
			const double y = static_cast<double>(maximum.y) - minimum.y;
			const double z = static_cast<double>(maximum.z) - minimum.z;
			return 2.0 * (x * y + x * z + y * z);
		}

		bool operator==(const AxisAlignedBox &) const = default;
	};
}
