#include "simulation/collision/shape_cast.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "convex_contact.hpp"
#include "mesh_contact.hpp"
#include "primitive_bounds.hpp"
#include "shape_cast_algorithm.hpp"
#include "simulation/collision/constants.hpp"

namespace spk::ShapeCasting
{
	namespace
	{
		using ConvexContact::times;

		void validate(const Motion &motion)
		{
			if (!std::isfinite(motion.translation.length()) || !std::isfinite(motion.rotation.length()) || !std::isfinite(motion.pivot.length()))
			{
				throw std::invalid_argument("Shape motion requires finite vectors");
			}
		}

		struct Rotation
		{
			Point axis{};
			double cosine = 1;
			double sine = 0;

			Rotation(const Point &rotation, double time)
			{
				const double angle = rotation.length();
				if (angle != 0)
				{
					axis = times(rotation, 1 / angle);
					cosine = std::cos(angle * time);
					sine = std::sin(angle * time);
				}
			}

			Point apply(const Point &point) const
			{
				return times(point, cosine) + times(axis.cross(point), sine) + times(axis, axis.dot(point) * (1 - cosine));
			}

			Point inverse(const Point &point) const
			{
				return times(point, cosine) - times(axis.cross(point), sine) + times(axis, axis.dot(point) * (1 - cosine));
			}
		};

		double radius(const Geometry::AxisAlignedBox &box, const Point &pivot)
		{
			Point extent;
			for (std::size_t i = 0; i < 3; ++i)
			{
				extent.data[i] = (std::max)(std::abs(box.minimum.data[i] - pivot.data[i]), std::abs(box.maximum.data[i] - pivot.data[i]));
			}
			return extent.length();
		}

		auto triangleSupport(const MeshContact::WorldTriangle &triangle)
		{
			return [&triangle](const Point &direction) {
				return *std::max_element(triangle.begin(), triangle.end(), [&](const Point &a, const Point &b) {
					return a.dot(direction) < b.dot(direction);
				});
			};
		}

		template <typename A, typename B>
		Result advance(const A &a, const B &b, const Motion &motion, double triangleRadius, double maximumTime)
		{
			const double speed = motion.translation.length() + motion.rotation.length() * triangleRadius;
			double time = 0;
			std::optional<Point> lastNormal;
			for (int iteration = 0; iteration < ::spk::Collision::Constants::AngularShapeCastMaxIterations; ++iteration)
			{
				const Rotation rotation(motion.rotation, time);
				const Point translation = times(motion.translation, time);
				const auto support = [&](const Point &direction) {
					return motion.pivot + rotation.apply(a(rotation.inverse(direction)) - motion.pivot) + translation;
				};
				const auto separation = convexDistance(support, b, {});
				if (std::isfinite(separation.upper) && separation.upper <= ContactTolerance)
				{
					Result result;
					result.status = time == 0 ? Status::InitialContact : Status::Impact;
					result.time = time;
					result.translation = translation;
					result.distance = translation.length();
					result.witness = separation.witness;
					result.normal = separation.separatingNormal.length() > 0 ? std::optional<Point>{separation.separatingNormal} : lastNormal;
					return result;
				}
				if (!std::isfinite(separation.lower) || separation.lower <= ContactTolerance * ::spk::Collision::Constants::ShapeCastSafetyFraction || speed == 0)
				{
					return Result{.status = Status::NonConvergent, .time = time};
				}
				if (separation.separatingNormal.length() > 0)
				{
					lastNormal = separation.separatingNormal;
				}
				// Bound the closing speed along the current fixed separating plane.
				// The rotational contribution is bounded for the entire remaining orbit.
				const auto normal = separation.separatingNormal;
				double closing = speed;
				if (normal.length() > 0)
				{
					const double projected = -normal.dot(motion.translation) + motion.rotation.cross(normal).length() * triangleRadius;
					closing = (std::min)(speed, projected + 8 * std::numeric_limits<double>::epsilon() * speed);
				}
				if (closing <= 0)
				{
					return {};
				}
				const double next = time + (separation.lower - ContactTolerance * ::spk::Collision::Constants::ShapeCastSafetyFraction) / closing;
				if (next > maximumTime)
				{
					return {};
				}
				if (!std::isfinite(next) || next <= time)
				{
					return Result{.status = Status::NonConvergent, .time = time};
				}
				time = next;
			}
			return Result{.status = Status::NonConvergent, .time = time};
		}
	}

	Matrix4x4 transformAt(const Matrix4x4 &initial, const Motion &motion, double time)
	{
		validate(motion);
		if (!std::isfinite(time) || time < 0 || time > 1)
		{
			throw std::invalid_argument("Shape motion time must be between zero and one");
		}
		const Rotation rotation(motion.rotation, time);
		Matrix4x4 result = initial;
		for (std::size_t column = 0; column < 4; ++column)
		{
			const Point point{initial[column][0], initial[column][1], initial[column][2]};
			const Point value = column == 3 ? motion.pivot + rotation.apply(point - motion.pivot) + times(motion.translation, time) : rotation.apply(point);
			result[column][0] = static_cast<float>(value.x);
			result[column][1] = static_cast<float>(value.y);
			result[column][2] = static_cast<float>(value.z);
		}
		return result;
	}

	Geometry::AxisAlignedBox motionBounds(const Geometry::AxisAlignedBox &initial, const Motion &motion)
	{
		validate(motion);
		if (!initial.isValid())
		{
			throw std::invalid_argument("Shape motion requires valid bounds");
		}
		if (motion.rotation == Point{})
		{
			return sweptBounds(initial, motion.translation);
		}
		const double orbitRadius = radius(initial, motion.pivot);
		// Arc length and the orbit diameter both bound displacement from
		// the initial position. Intersect that bound with the full orbit.
		const double travel = orbitRadius * (std::min)(motion.rotation.length(), 2.0) + ContactTolerance;
		const double r = orbitRadius + ContactTolerance;
		Geometry::AxisAlignedBox result;
		for (std::size_t i = 0; i < 3; ++i)
		{
			const double minimum = (std::max)(motion.pivot.data[i] - r, initial.minimum.data[i] - travel);
			const double maximum = (std::min)(motion.pivot.data[i] + r, initial.maximum.data[i] + travel);
			result.minimum.data[i] = PrimitiveBounds::outward(minimum + (std::min)(0.0, motion.translation.data[i]), false);
			result.maximum.data[i] = PrimitiveBounds::outward(maximum + (std::max)(0.0, motion.translation.data[i]), true);
		}
		return result;
	}

	Result castMotion(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Motion &motion)
	{
		validate(motion);
		if (motion.rotation == Point{} || moving.empty() || obstacle.empty())
		{
			return cast(moving, movingTransform, obstacle, obstacleTransform, motion.translation);
		}
		const auto initialBounds = bounds(moving, movingTransform);
		const auto targetBounds = bounds(obstacle, obstacleTransform);
		if (!motionBounds(initialBounds, motion).overlaps(targetBounds))
		{
			return {};
		}
		const auto source = MeshContact::prepare(moving);
		const auto target = MeshContact::prepare(obstacle);
		const auto initial = cast(source, movingTransform, target, obstacleTransform, {});
		if (initial.hit())
		{
			return initial;
		}
		Result best;
		std::optional<Result> unresolved;
		const auto visitPair = [&](const MeshContact::WorldTriangle &first, const MeshContact::WorldTriangle &second) {
			// A singular affine transform can collapse an indexed triangle.
			if ((first[1] - first[0]).cross(first[2] - first[0]).length() == 0 || (second[1] - second[0]).cross(second[2] - second[0]).length() == 0)
			{
				return false;
			}
			const auto triangleRadius = (std::max)({(first[0] - motion.pivot).length(), (first[1] - motion.pivot).length(), (first[2] - motion.pivot).length()});
			const auto result = advance(triangleSupport(first), triangleSupport(second), motion, triangleRadius, best.hit() ? best.time : 1.0);
			if (result.hit() && (!best.hit() || result.time < best.time))
			{
				best = result;
			}
			else if (result.status == Status::NonConvergent && (!unresolved || result.time < unresolved->time))
			{
				unresolved = result;
			}
			return best.hit() && best.time == 0;
		};
		MeshContact::visitMotionPairs(source, movingTransform, target, obstacleTransform, motion, visitPair);
		if (unresolved && (!best.hit() || unresolved->time < best.time))
		{
			return *unresolved;
		}
		return best;
	}

}
