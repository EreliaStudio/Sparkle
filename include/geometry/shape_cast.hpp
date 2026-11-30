#pragma once

#include <variant>

#include "geometry/contact.hpp"

namespace spk::Geometry
{
	using MovingShape = std::variant<Sphere, Capsule>;
	using CastTarget = std::variant<Sphere, Capsule, OrientedBox, Triangle>;

	struct ShapeCast
	{
		enum class Status
		{
			Miss,
			Hit,
			InitialOverlap,
			InvalidInput,
			Indeterminate
		};

		Status status = Status::Indeterminate;
		double fraction = 0.0;
		double safeFraction = 0.0;
		Contact contact{};
	};

	namespace ShapeCastAlgorithm
	{
		// Fixed-orientation translation against a stationary convex target.
		// A hit may be a conservative proximity stop rather than exact touching.
		// Never advance past safeFraction. Indeterminate is not a miss.
		[[nodiscard]] ShapeCast cast(const MovingShape &moving, const Vector &displacement, const CastTarget &target, double tolerance = 1e-8);
		[[nodiscard]] MovingShape translate(const MovingShape &shape, const Vector &displacement);
	}
}
