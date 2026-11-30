#pragma once

#include <algorithm>
#include <cmath>

#include "exception.hpp"
#include "math/vector3.hpp"

namespace spk::Geometry
{
	using Vector = TVector3<double>;

	class Ray
	{
	private:
		Vector _origin;
		Vector _direction;
		double _distance;

		[[nodiscard]] static Vector _normalize(const Vector &direction)
		{
			if (!std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z))
			{
				throw Exception("Ray direction must be finite");
			}
			const double scale = std::max({std::abs(direction.x), std::abs(direction.y), std::abs(direction.z)});
			if (scale == 0.0)
			{
				throw Exception("Ray direction must be nonzero");
			}
			const Vector scaled = direction / Vector{scale, scale, scale};
			const double length = std::hypot(scaled.x, scaled.y, scaled.z);
			return scaled / Vector{length, length, length};
		}

	public:
		Ray(const Vector &origin, const Vector &direction, double distance) :
			_origin(origin),
			_direction(_normalize(direction)),
			_distance(distance)
		{
			if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z) || !std::isfinite(distance) || distance < 0.0)
			{
				throw Exception("Ray origin and nonnegative distance must be finite");
			}
		}

		[[nodiscard]] const Vector &origin() const noexcept
		{
			return _origin;
		}

		[[nodiscard]] const Vector &direction() const noexcept
		{
			return _direction;
		}

		[[nodiscard]] double distance() const noexcept
		{
			return _distance;
		}

		// Distance parameter is in world units. The finite interval is [0, distance()].
		[[nodiscard]] Vector pointAt(double distance) const noexcept
		{
			return _origin + _direction * Vector{distance, distance, distance};
		}
	};

	struct Segment
	{
		Vector start;
		Vector end;

		// A zero-length segment is a point query, represented by a zero-distance ray.
		[[nodiscard]] Ray ray() const
		{
			const Vector delta = end - start;
			const double distance = std::hypot(delta.x, delta.y, delta.z);
			return Ray(start, distance == 0.0 ? Vector{1.0, 0.0, 0.0} : delta, distance);
		}
	};
}
