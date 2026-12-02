#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

#include "geometry/axis_aligned_box.hpp"
#include "math/vector3.hpp"

namespace spk::Geometry
{
	class Ray
	{
	private:
		Vector3 _origin;
		TVector3<double> _direction;

	public:
		struct Interval
		{
			double entry;
			double exit;
		};

		// The direction is normalized once, in double precision. Distances are
		// measured from the origin in world units.
		Ray(const Vector3 &origin, const Vector3 &direction) :
			_origin(origin)
		{
			const double length = std::hypot(static_cast<double>(direction.x), static_cast<double>(direction.y), static_cast<double>(direction.z));
			if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z) || !std::isfinite(length) || length == 0)
			{
				throw std::invalid_argument("Ray requires a finite origin and a finite nonzero direction");
			}
			_direction = {direction.x / length, direction.y / length, direction.z / length};
		}

		[[nodiscard]] const Vector3 &origin() const noexcept
		{
			return _origin;
		}

		[[nodiscard]] const TVector3<double> &direction() const noexcept
		{
			return _direction;
		}

		// Closed ray interval clipped to [0, maximumDistance]. A ray beginning
		// inside the box has entry zero. This is a bounds query, not a surface hit.
		[[nodiscard]] std::optional<Interval> intersect(const AxisAlignedBox &box, double maximumDistance) const
		{
			if (!box.isValid() || !std::isfinite(maximumDistance) || maximumDistance < 0)
			{
				throw std::invalid_argument("Ray intersection requires valid bounds and a finite nonnegative distance");
			}
			Interval interval{0, maximumDistance};
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				const double origin = _origin.data[axis];
				const double direction = _direction.data[axis];
				const double minimum = box.minimum.data[axis];
				const double maximum = box.maximum.data[axis];
				if (direction == 0)
				{
					if (origin < minimum || origin > maximum)
					{
						return std::nullopt;
					}
					continue;
				}
				double entry = (minimum - origin) / direction;
				double exit = (maximum - origin) / direction;
				if (entry > exit)
				{
					std::swap(entry, exit);
				}
				interval.entry = (std::max)(interval.entry, entry);
				interval.exit = (std::min)(interval.exit, exit);
				if (interval.entry > interval.exit)
				{
					return std::nullopt;
				}
			}
			return interval;
		}
	};
}
