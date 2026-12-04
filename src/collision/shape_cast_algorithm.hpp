#pragma once

#include "collision/constants.hpp"
#include "collision/shape_cast.hpp"
#include "convex_contact.hpp"
#include "penetration.hpp"

namespace spk::ShapeCasting
{
	// Absolute world-unit tolerance. Distance must converge to a tighter
	// interval before conservative advancement can use its separating plane.
	inline constexpr double ContactTolerance = ::spk::Collision::Constants::ShapeCastImpactTolerance;
	inline constexpr double DistanceTolerance = ::spk::Collision::Constants::GjkDistanceTolerance;

	template <typename A, typename B>
	Distance convexDistance(const A &a, const B &b, const Point &translation, Penetration::Seed *seed = nullptr)
	{
		using ConvexContact::times;
		std::array<Point, 4> simplex{};
		std::array<Witness, 4> witnesses{};
		const auto support = [&](const Point &direction) {
			return Witness{a(direction) + translation, b(-direction)};
		};
		witnesses[0] = support({1, 0, 0});
		simplex[0] = witnesses[0].moving - witnesses[0].obstacle;
		std::size_t count = 1;
		Point closest = simplex[0];
		Witness witness = witnesses[0];
		Point previousNormal{};
		Distance result;
		for (int iteration = 0; iteration < ::spk::Collision::Constants::GjkDistanceMaxIterations; ++iteration)
		{
			const double upper = closest.length();
			result = {0, upper, witness, previousNormal, false};
			if (!std::isfinite(upper))
			{
				return result;
			}
			if (upper <= DistanceTolerance)
			{
				result.converged = true;
				if (seed != nullptr)
				{
					seed->vertices = witnesses;
					seed->count = count;
				}
				return result;
			}
			const Point normal = times(closest, 1 / upper);
			result.separatingNormal = normal;
			previousNormal = normal;
			const Witness next = support(-normal);
			const Point difference = next.moving - next.obstacle;
			const double lower = (std::max)(0.0, difference.dot(normal));
			if (!std::isfinite(lower) || lower > upper + DistanceTolerance)
			{
				return result;
			}
			result.lower = (std::min)(lower, upper);
			if (upper - lower <= DistanceTolerance)
			{
				result.converged = true;
				return result;
			}
			const auto end = simplex.begin() + static_cast<std::ptrdiff_t>(count);
			if (count == simplex.size() || std::find(simplex.begin(), end, difference) != end)
			{
				return result;
			}
			simplex[count] = difference;
			witnesses[count++] = next;
			const auto previousCount = count;
			std::array<double, 4> weights{};
			unsigned selected = 0;
			closest = ConvexContact::reduce(simplex, count, &weights, &selected);
			witness = {};
			std::size_t output = 0;
			for (std::size_t i = 0; i < previousCount; ++i)
			{
				witness.moving += times(witnesses[i].moving, weights[i]);
				witness.obstacle += times(witnesses[i].obstacle, weights[i]);
				if ((selected & (1u << i)) != 0)
				{
					witnesses[output++] = witnesses[i];
				}
			}
		}
		return result;
	}

	template <typename A, typename B>
	Result convexCast(const A &a, const B &b, const Point &displacement, bool surface = false)
	{
		using ConvexContact::times;
		Result result;
		double time = 0;
		std::optional<Point> lastNormal;
		for (int iteration = 0; iteration < ::spk::Collision::Constants::LinearShapeCastMaxIterations; ++iteration)
		{
			const auto translation = times(displacement, time);
			Penetration::Seed seed;
			const auto separation = convexDistance(a, b, translation, time == 0 && !surface ? &seed : nullptr);
			if (std::isfinite(separation.upper) && separation.upper <= ContactTolerance)
			{
				result.status = time == 0 ? Status::InitialContact : Status::Impact;
				result.time = time;
				result.translation = translation;
				result.distance = displacement.length() * time;
				if (time == 0 && !surface)
				{
					return Penetration::solve(a, b, separation.witness, separation.separatingNormal, seed);
				}
				result.witness = separation.witness;
				result.normal = lastNormal;
				return result;
			}
			if (separation.lower <= ContactTolerance * ::spk::Collision::Constants::ShapeCastSafetyFraction)
			{
				result.status = Status::NonConvergent;
				return result;
			}
			const auto normal = separation.separatingNormal;
			lastNormal = normal;
			const double closing = -normal.dot(displacement);
			if (closing <= 0)
			{
				return result;
			}
			// A supporting plane is a lower bound, unlike the simplex distance.
			// No point of either convex set can cross it before this time.
			const double next = time + (separation.lower - ContactTolerance * ::spk::Collision::Constants::ShapeCastSafetyFraction) / closing;
			if (next > 1)
			{
				return result;
			}
			if (!std::isfinite(next) || next <= time)
			{
				result.status = Status::NonConvergent;
				return result;
			}
			time = next;
		}
		result.status = Status::NonConvergent;
		return result;
	}
}
