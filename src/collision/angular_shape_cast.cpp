#include "collision/shape_cast.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <type_traits>

#include "collision/constants.hpp"
#include "convex_contact.hpp"
#include "primitive_bounds.hpp"
#include "shape_cast_algorithm.hpp"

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

		Point worldPoint(const Matrix4x4 &matrix, const Vector3 &p)
		{
			Point result;
			for (std::size_t i = 0; i < 3; ++i)
			{
				result.data[i] = static_cast<double>(matrix[0][i]) * p.x + static_cast<double>(matrix[1][i]) * p.y + static_cast<double>(matrix[2][i]) * p.z + matrix[3][i];
			}
			return result;
		}

		// A mesh is a union of triangle surfaces, not its convex hull.
		template <typename Shape, typename Visitor>
		void visitSupports(const Shape &shape, const Matrix4x4 &matrix, const Visitor &visitor)
		{
			if constexpr (std::is_same_v<Shape, Geometry::Mesh>)
			{
				const auto vertices = shape.vertices();
				const auto indices = shape.indices();
				for (std::size_t i = 0; i < indices.size(); i += 3)
				{
					const std::array<Point, 3> triangle{worldPoint(matrix, vertices[indices[i]]), worldPoint(matrix, vertices[indices[i + 1]]), worldPoint(matrix, vertices[indices[i + 2]])};
					visitor([&](const Point &direction) {
						return *std::max_element(triangle.begin(), triangle.end(), [&](const Point &a, const Point &b) {
							return a.dot(direction) < b.dot(direction);
						});
					});
				}
			}
			else
			{
				visitor([&](const Point &direction) {
					return ConvexContact::support(shape, matrix, direction);
				});
			}
		}

		template <typename A, typename B>
		Result advance(const A &a, const B &b, const Motion &motion, double speed, double maximumTime)
		{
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
				// Every point moves at most speed * dt. A lower bound on
				// separation certifies that no contact is skipped, including
				// complete revolutions and impacts between endpoint poses.
				const double next = time + (separation.lower - ContactTolerance * ::spk::Collision::Constants::ShapeCastSafetyFraction) / speed;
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
		const double r = radius(initial, motion.pivot) + ContactTolerance;
		Geometry::AxisAlignedBox result;
		for (std::size_t i = 0; i < 3; ++i)
		{
			result.minimum.data[i] = PrimitiveBounds::outward(motion.pivot.data[i] - r + (std::min)(0.0, motion.translation.data[i]), false);
			result.maximum.data[i] = PrimitiveBounds::outward(motion.pivot.data[i] + r + (std::max)(0.0, motion.translation.data[i]), true);
		}
		return result;
	}

	template <typename A, typename B, typename Dispatch>
	Result castMotionImpl(const A &moving, const Matrix4x4 &movingTransform, const B &obstacle, const Matrix4x4 &obstacleTransform, const Motion &motion, const Dispatch &dispatch)
	{
		validate(motion);
		if (motion.rotation == Point{})
		{
			return cast(moving, movingTransform, obstacle, obstacleTransform, motion.translation);
		}
		const auto initialBounds = bounds(moving, movingTransform);
		const auto targetBounds = bounds(obstacle, obstacleTransform);
		if (!motionBounds(initialBounds, motion).overlaps(targetBounds))
		{
			return {};
		}
		const auto initial = cast(moving, movingTransform, obstacle, obstacleTransform, {});
		if (initial.hit())
		{
			return initial;
		}
		const double speed = motion.translation.length() + motion.rotation.length() * radius(initialBounds, motion.pivot);
		Result best;
		std::optional<Result> unresolved;
		const auto visitPair = [&](const auto &a, const auto &b) {
			visitSupports(a, movingTransform, [&](const auto &first) {
				visitSupports(b, obstacleTransform, [&](const auto &second) {
					const auto result = advance(first, second, motion, speed, best.hit() ? best.time : 1.0);
					if (result.hit() && (!best.hit() || result.time < best.time))
					{
						best = result;
					}
					else if (result.status == Status::NonConvergent && (!unresolved || result.time < unresolved->time))
					{
						unresolved = result;
					}
				});
			});
		};
		dispatch(visitPair);
		if (unresolved && (!best.hit() || unresolved->time < best.time))
		{
			return *unresolved;
		}
		return best;
	}

	Result castMotion(const Geometry::Mesh &moving, const Matrix4x4 &movingTransform, const Geometry::Mesh &obstacle, const Matrix4x4 &obstacleTransform, const Motion &motion)
	{
		if (moving.indexCount() == 0 || obstacle.indexCount() == 0)
		{
			(void)bounds(moving, movingTransform);
			(void)bounds(obstacle, obstacleTransform);
			validate(motion);
			return {};
		}
		return castMotionImpl(moving, movingTransform, obstacle, obstacleTransform, motion, [&](const auto &visitPair) {
			visitPair(moving, obstacle);
		});
	}

	Result castMotion(const CollisionGeometry::Shape &moving, const Matrix4x4 &movingTransform, const CollisionGeometry::Shape &obstacle, const Matrix4x4 &obstacleTransform, const Motion &motion)
	{
		if (const auto *first = std::get_if<Geometry::Mesh>(&moving))
		{
			if (const auto *second = std::get_if<Geometry::Mesh>(&obstacle))
			{
				return castMotion(*first, movingTransform, *second, obstacleTransform, motion);
			}
		}
		return castMotionImpl(moving, movingTransform, obstacle, obstacleTransform, motion, [&](const auto &visitPair) {
			std::visit(visitPair, moving, obstacle);
		});
	}
}
