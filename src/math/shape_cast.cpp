#include "geometry/shape_cast.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>

#include "geometry/bounds.hpp"

namespace spk::Geometry
{
	namespace
	{
		[[nodiscard]] Vector multiply(const Vector &vector, double scalar)
		{
			return vector * Vector{scalar, scalar, scalar};
		}

		[[nodiscard]] Vector anchor(const Sphere &sphere)
		{
			return sphere.center;
		}

		[[nodiscard]] Vector anchor(const Capsule &capsule)
		{
			return capsule.spine.start;
		}

		[[nodiscard]] double support(const Sphere &sphere, const Vector &axis, const Vector &origin)
		{
			return (sphere.center - origin).dot(axis) + sphere.radius;
		}

		[[nodiscard]] double support(const Capsule &capsule, const Vector &axis, const Vector &origin)
		{
			return std::max((capsule.spine.start - origin).dot(axis), (capsule.spine.end - origin).dot(axis)) + capsule.radius;
		}

		[[nodiscard]] double support(const OrientedBox &box, const Vector &axis, const Vector &origin)
		{
			return (box.center - origin).dot(axis) + box.halfExtents.x * std::abs(box.axis[0].dot(axis)) + box.halfExtents.y * std::abs(box.axis[1].dot(axis)) + box.halfExtents.z * std::abs(box.axis[2].dot(axis));
		}

		[[nodiscard]] double support(const Triangle &triangle, const Vector &axis, const Vector &origin)
		{
			return std::max({(triangle.a - origin).dot(axis), (triangle.b - origin).dot(axis), (triangle.c - origin).dot(axis)});
		}
	}

	namespace ShapeCastAlgorithm
	{
		MovingShape translate(const MovingShape &shape, const Vector &displacement)
		{
			const auto visit = [&](auto value) -> MovingShape {
				using Type = std::decay_t<decltype(value)>;
				if constexpr (std::is_same_v<Type, Sphere>)
				{
					value.center += displacement;
				}
				else
				{
					value.spine.start += displacement;
					value.spine.end += displacement;
				}
				return value;
			};
			return std::visit(visit, shape);
		}

		ShapeCast cast(const MovingShape &moving, const Vector &displacement, const CastTarget &target, double tolerance)
		{
			using Status = ShapeCast::Status;
			using ContactStatus = Contact::Status;
			if (!BoundsAlgorithm::finite(displacement) || !std::isfinite(tolerance) || tolerance <= 0.0)
			{
				return {Status::InvalidInput};
			}
			double fraction = 0.0;
			double safe = 0.0;
			Contact last;
			for (unsigned iteration = 0; iteration < 64; ++iteration)
			{
				const auto current = translate(moving, multiply(displacement, fraction));
				const auto contact = [](const auto &first, const auto &second) {
					return ContactAlgorithm::overlap(first, second);
				};
				last = std::visit(contact, current, target);
				if (last.status == ContactStatus::InvalidInput)
				{
					return {fraction == 0.0 ? Status::InvalidInput : Status::Indeterminate, fraction, safe, last};
				}
				if (last.status == ContactStatus::Penetrating)
				{
					return {fraction == 0.0 ? Status::InitialOverlap : Status::Indeterminate, fraction, safe, last};
				}
				if ((last.status != ContactStatus::Separated && last.status != ContactStatus::Touching) || !last.normalValid)
				{
					return {Status::Indeterminate, fraction, safe, last};
				}
				const auto normal = last.normal;
				const double length = std::hypot(normal.x, normal.y, normal.z);
				if (!std::isfinite(length) || std::abs(length - 1.0) > 1e-8)
				{
					return {Status::Indeterminate, fraction, safe, last};
				}
				const auto getAnchor = [](const auto &shape) {
					return anchor(shape);
				};
				const auto origin = std::visit(getAnchor, current);
				const auto minimumSupport = [&](const auto &shape) {
					return support(shape, -normal, origin);
				};
				const double minimum = -std::visit(minimumSupport, current);
				const auto maximumSupport = [&](const auto &shape) {
					return support(shape, normal, origin);
				};
				const double maximum = std::visit(maximumSupport, target);
				const double gap = minimum - maximum;
				const double closing = -displacement.dot(normal);
				if (!std::isfinite(gap) || !std::isfinite(closing) || gap < 0.0)
				{
					return {Status::Indeterminate, fraction, safe, last};
				}
				// The supporting plane bounds the entire convex target, not
				// just a sampled point. A nonclosing plane certifies the path.
				if (closing <= 0.0)
				{
					return {Status::Miss, 1.0, 1.0, last};
				}
				safe = fraction;
				const double margin = tolerance + 32.0 * std::numeric_limits<double>::epsilon() * std::max({1.0, std::abs(minimum), std::abs(maximum), std::abs(closing)});
				if (gap <= 2.0 * margin)
				{
					return {Status::Hit, fraction, safe, last};
				}
				const double advance = (gap - margin) / closing;
				if (advance > 1.0 - fraction)
				{
					return {Status::Miss, 1.0, 1.0, last};
				}
				const double next = std::nextafter(fraction + advance, fraction);
				if (!std::isfinite(next) || next <= fraction)
				{
					return {Status::Indeterminate, fraction, safe, last};
				}
				fraction = next;
			}
			return {Status::Indeterminate, fraction, safe, last};
		}
	}
}
