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
			throw std::invalid_argument("Collision bounds exceed the finite world coordinate range");
		}
		const float rounded = static_cast<float>(value);
		if ((upper && rounded < value) || (!upper && rounded > value))
		{
			return std::nextafter(rounded, upper ? std::numeric_limits<float>::infinity() : -std::numeric_limits<float>::infinity());
		}
		return rounded;
	}

}
