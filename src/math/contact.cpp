#include "geometry/contact.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace spk::Geometry
{
	namespace
	{
		using Status = Contact::Status;

		[[nodiscard]] bool finite(const Vector &v)
		{
			return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
		}

		[[nodiscard]] double magnitude(const Vector &v)
		{
			return std::hypot(v.x, v.y, v.z);
		}

		[[nodiscard]] Vector multiply(const Vector &v, double scalar)
		{
			return v * Vector{scalar, scalar, scalar};
		}

		[[nodiscard]] bool valid(const Sphere &sphere)
		{
			return finite(sphere.center) && std::isfinite(sphere.radius) && sphere.radius > 0.0;
		}

		[[nodiscard]] bool valid(const Capsule &capsule)
		{
			return finite(capsule.spine.start) && finite(capsule.spine.end) && std::isfinite(capsule.radius) && capsule.radius > 0.0;
		}

		[[nodiscard]] bool valid(const OrientedBox &box)
		{
			if (!finite(box.center) || !finite(box.halfExtents) || box.halfExtents.x <= 0.0 || box.halfExtents.y <= 0.0 || box.halfExtents.z <= 0.0)
			{
				return false;
			}
			constexpr double tolerance = 1e-8;
			for (const auto &axis : box.axis)
			{
				if (!finite(axis) || std::abs(magnitude(axis) - 1.0) > tolerance)
				{
					return false;
				}
			}
			return std::abs(box.axis[0].dot(box.axis[1])) <= tolerance && std::abs(box.axis[0].dot(box.axis[2])) <= tolerance && std::abs(box.axis[1].dot(box.axis[2])) <= tolerance;
		}

		[[nodiscard]] Vector localPoint(const OrientedBox &box, const Vector &point)
		{
			const auto delta = point - box.center;
			return {delta.dot(box.axis[0]), delta.dot(box.axis[1]), delta.dot(box.axis[2])};
		}

		[[nodiscard]] Vector worldDirection(const OrientedBox &box, const Vector &direction)
		{
			return multiply(box.axis[0], direction.x) + multiply(box.axis[1], direction.y) + multiply(box.axis[2], direction.z);
		}

		[[nodiscard]] Vector worldPoint(const OrientedBox &box, const Vector &point)
		{
			return box.center + worldDirection(box, point);
		}

		[[nodiscard]] Vector clampPoint(const Vector &point, const Vector &extent)
		{
			return {std::clamp(point.x, -extent.x, extent.x), std::clamp(point.y, -extent.y, extent.y), std::clamp(point.z, -extent.z, extent.z)};
		}

		[[nodiscard]] std::optional<Vector> closestPoint(const Segment &segment, const Vector &point)
		{
			const auto direction = segment.end - segment.start;
			const double length = magnitude(direction);
			if (!std::isfinite(length))
			{
				return std::nullopt;
			}
			if (length == 0.0)
			{
				return segment.start;
			}
			const auto axis = direction / Vector{length, length, length};
			const double projection = (point - segment.start).dot(axis);
			if (!std::isfinite(projection))
			{
				return std::nullopt;
			}
			const auto closest = segment.start + multiply(axis, std::clamp(projection, 0.0, length));
			return finite(closest) ? std::optional<Vector>{closest} : std::nullopt;
		}

		struct PointPair
		{
			Vector first;
			Vector second;
			double distance = std::numeric_limits<double>::infinity();

			void consider(const Vector &a, const Vector &b)
			{
				const double candidate = magnitude(a - b);
				if (std::isfinite(candidate) && candidate < distance)
				{
					first = a;
					second = b;
					distance = candidate;
				}
			}
		};

		[[nodiscard]] std::optional<PointPair> closestPair(const Segment &a, const Segment &b)
		{
			PointPair best;
			for (const auto &point : {a.start, a.end})
			{
				const auto closest = closestPoint(b, point);
				if (!closest)
				{
					return std::nullopt;
				}
				best.consider(point, *closest);
			}
			for (const auto &point : {b.start, b.end})
			{
				const auto closest = closestPoint(a, point);
				if (!closest)
				{
					return std::nullopt;
				}
				best.consider(*closest, point);
			}
			const auto ad = a.end - a.start;
			const auto bd = b.end - b.start;
			const double al = magnitude(ad);
			const double bl = magnitude(bd);
			if (al > 0.0 && bl > 0.0)
			{
				const auto u = ad / Vector{al, al, al};
				const auto v = bd / Vector{bl, bl, bl};
				const auto cross = u.cross(v);
				const double determinant = cross.dot(cross);
				if (determinant > 0.0)
				{
					const auto offset = b.start - a.start;
					const double t = offset.cross(v).dot(cross) / determinant;
					const double s = offset.cross(u).dot(cross) / determinant;
					if (!std::isfinite(t) || !std::isfinite(s))
					{
						return std::nullopt;
					}
					if (t >= 0.0 && t <= al && s >= 0.0 && s <= bl)
					{
						best.consider(a.start + multiply(u, t), b.start + multiply(v, s));
					}
				}
				else if (cross != Vector{})
				{
					// Underflow in a nonparallel line pair leaves the interior
					// minimum unresolved; endpoint distances alone are insufficient.
					return std::nullopt;
				}
			}
			return std::isfinite(best.distance) ? std::optional<PointPair>{best} : std::nullopt;
		}

		[[nodiscard]] Contact radialContact(const Vector &first, double firstRadius, const Vector &second, double secondRadius)
		{
			const auto delta = first - second;
			const double distance = magnitude(delta);
			const double radius = firstRadius + secondRadius;
			if (!std::isfinite(distance) || !std::isfinite(radius))
			{
				return {Status::Indeterminate};
			}
			Contact result{distance > radius ? Status::Separated : (distance == radius ? Status::Touching : Status::Penetrating)};
			if (distance == 0.0)
			{
				// Coincident closest points establish overlap but do not
				// establish a unique separation direction or witness pair.
				return result;
			}
			result.normal = delta / Vector{distance, distance, distance};
			result.firstPoint = first - multiply(result.normal, firstRadius);
			result.secondPoint = second + multiply(result.normal, secondRadius);
			result.penetration = std::max(0.0, radius - distance);
			result.penetrationValid = distance <= radius;
			result.separation = std::max(0.0, distance - radius);
			result.separationValid = distance >= radius;
			result.normalValid = true;
			result.witnessValid = finite(result.firstPoint) && finite(result.secondPoint);
			return result;
		}

		[[nodiscard]] std::optional<PointPair> closestSegmentBox(const Segment &segment, const Vector &extent)
		{
			const Vector delta = segment.end - segment.start;
			if (!finite(segment.start) || !finite(segment.end) || !finite(delta))
			{
				return std::nullopt;
			}
			const std::array<double, 3> origin{segment.start.x, segment.start.y, segment.start.z};
			const std::array<double, 3> direction{delta.x, delta.y, delta.z};
			const std::array<double, 3> half{extent.x, extent.y, extent.z};
			std::array<double, 8> cut{0.0, 1.0};
			std::size_t count = 2;
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				if (direction[axis] == 0.0)
				{
					continue;
				}
				for (const double bound : {-half[axis], half[axis]})
				{
					const double t = (bound - origin[axis]) / direction[axis];
					if (t > 0.0 && t < 1.0)
					{
						cut[count++] = t;
					}
				}
			}
			std::sort(cut.begin(), cut.begin() + count);
			PointPair best;
			const auto evaluate = [&](double t) {
				const auto point = segment.start + multiply(delta, t);
				best.consider(point, clampPoint(point, extent));
			};
			for (std::size_t i = 0; i < count; ++i)
			{
				evaluate(cut[i]);
			}
			// Between consecutive face crossings the squared distance to
			// the box is quadratic. Minimize each piece on its own interval.
			for (std::size_t i = 1; i < count; ++i)
			{
				const double low = cut[i - 1];
				const double high = cut[i];
				const double middle = (low + high) * 0.5;
				double numerator = 0.0;
				double denominator = 0.0;
				for (std::size_t axis = 0; axis < 3; ++axis)
				{
					const double sample = origin[axis] + direction[axis] * middle;
					if (sample < -half[axis] || sample > half[axis])
					{
						const double bound = std::clamp(sample, -half[axis], half[axis]);
						numerator += direction[axis] * (origin[axis] - bound);
						denominator += direction[axis] * direction[axis];
					}
				}
				if (!std::isfinite(numerator) || !std::isfinite(denominator))
				{
					return std::nullopt;
				}
				if (denominator > 0.0)
				{
					evaluate(std::clamp(-numerator / denominator, low, high));
				}
				else
				{
					evaluate(middle);
				}
			}
			return std::isfinite(best.distance) ? std::optional<PointPair>{best} : std::nullopt;
		}

		[[nodiscard]] bool valid(const Triangle &triangle)
		{
			return finite(triangle.a) && finite(triangle.b) && finite(triangle.c);
		}

		[[nodiscard]] std::optional<Vector> triangleNormal(const Triangle &triangle)
		{
			const auto ab = triangle.b - triangle.a;
			const auto ac = triangle.c - triangle.a;
			const double scale = std::max(magnitude(ab), magnitude(ac));
			if (!std::isfinite(scale) || scale == 0.0)
			{
				return std::nullopt;
			}
			const auto normal = (ab / Vector{scale, scale, scale}).cross(ac / Vector{scale, scale, scale});
			const double length = magnitude(normal);
			if (!std::isfinite(length) || length <= 32.0 * std::numeric_limits<double>::epsilon())
			{
				return std::nullopt;
			}
			return normal / Vector{length, length, length};
		}

		[[nodiscard]] std::optional<Vector> closestPoint(const Triangle &triangle, const Vector &point, const Vector &normal)
		{
			const auto relative = point - triangle.a;
			const double signedDistance = relative.dot(normal);
			if (!std::isfinite(signedDistance))
			{
				return std::nullopt;
			}
			const auto projected = point - multiply(normal, signedDistance);
			const std::array<Segment, 3> edges{Segment{triangle.a, triangle.b}, Segment{triangle.b, triangle.c}, Segment{triangle.c, triangle.a}};
			bool inside = true;
			PointPair best;
			for (const auto &edge : edges)
			{
				const auto direction = edge.end - edge.start;
				const double length = magnitude(direction);
				if (!std::isfinite(length) || length == 0.0)
				{
					return std::nullopt;
				}
				const auto unit = direction / Vector{length, length, length};
				const double side = unit.cross(projected - edge.start).dot(normal);
				if (!std::isfinite(side))
				{
					return std::nullopt;
				}
				inside = inside && side >= 0.0;
				const auto edgePoint = closestPoint(edge, point);
				if (!edgePoint)
				{
					return std::nullopt;
				}
				best.consider(point, *edgePoint);
			}
			if (inside && finite(projected))
			{
				return projected;
			}
			return std::isfinite(best.distance) ? std::optional<Vector>{best.second} : std::nullopt;
		}

		[[nodiscard]] double projectedRadius(const OrientedBox &box, const Vector &axis)
		{
			return box.halfExtents.x * std::abs(axis.dot(box.axis[0])) + box.halfExtents.y * std::abs(axis.dot(box.axis[1])) + box.halfExtents.z * std::abs(axis.dot(box.axis[2]));
		}
	}

	Contact Contact::reversed() const noexcept
	{
		auto result = *this;
		result.normal = -normal;
		std::swap(result.firstPoint, result.secondPoint);
		std::swap(result.firstFeature, result.secondFeature);
		return result;
	}

	namespace ContactAlgorithm
	{
		Contact overlap(const Sphere &first, const Sphere &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			return radialContact(first.center, first.radius, second.center, second.radius);
		}

		Contact overlap(const Sphere &first, const Capsule &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			const auto closest = closestPoint(second.spine, first.center);
			return closest ? radialContact(first.center, first.radius, *closest, second.radius) : Contact{Status::Indeterminate};
		}

		Contact overlap(const Capsule &first, const Sphere &second)
		{
			return overlap(second, first).reversed();
		}

		Contact overlap(const Capsule &first, const Capsule &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			const auto pair = closestPair(first.spine, second.spine);
			return pair ? radialContact(pair->first, first.radius, pair->second, second.radius) : Contact{Status::Indeterminate};
		}

		Contact overlap(const Sphere &first, const OrientedBox &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			const auto local = localPoint(second, first.center);
			if (!finite(local))
			{
				return {Status::Indeterminate};
			}
			const auto closest = clampPoint(local, second.halfExtents);
			if (closest != local)
			{
				auto result = radialContact(local, first.radius, closest, 0.0);
				if (result.normalValid)
				{
					result.normal = worldDirection(second, result.normal);
					result.firstPoint = worldPoint(second, result.firstPoint);
					result.secondPoint = worldPoint(second, result.secondPoint);
					result.witnessValid = finite(result.firstPoint) && finite(result.secondPoint);
				}
				return result;
			}
			const std::array<double, 3> coordinates{local.x, local.y, local.z};
			const std::array<double, 3> extents{second.halfExtents.x, second.halfExtents.y, second.halfExtents.z};
			std::size_t axis = 0;
			double clearance = extents[0] - std::abs(coordinates[0]);
			for (std::size_t i = 1; i < 3; ++i)
			{
				const double candidate = extents[i] - std::abs(coordinates[i]);
				if (candidate < clearance)
				{
					axis = i;
					clearance = candidate;
				}
			}
			const auto normal = multiply(second.axis[axis], coordinates[axis] < 0.0 ? -1.0 : 1.0);
			const double penetration = clearance + first.radius;
			if (!std::isfinite(penetration))
			{
				return {Status::Indeterminate};
			}
			const auto firstPoint = first.center - multiply(normal, first.radius);
			const auto secondPoint = first.center + multiply(normal, clearance);
			return {Status::Penetrating, penetration, normal, firstPoint, secondPoint, true, true, finite(firstPoint) && finite(secondPoint)};
		}

		Contact overlap(const OrientedBox &first, const Sphere &second)
		{
			return overlap(second, first).reversed();
		}

		Contact overlap(const Capsule &first, const OrientedBox &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			if (first.spine.start == first.spine.end)
			{
				return overlap(Sphere{first.spine.start, first.radius}, second);
			}
			const Segment local{localPoint(second, first.spine.start), localPoint(second, first.spine.end)};
			const auto pair = closestSegmentBox(local, second.halfExtents);
			if (!pair)
			{
				return {Status::Indeterminate};
			}
			auto result = radialContact(pair->first, first.radius, pair->second, 0.0);
			if (result.normalValid)
			{
				result.normal = worldDirection(second, result.normal);
				result.firstPoint = worldPoint(second, result.firstPoint);
				result.secondPoint = worldPoint(second, result.secondPoint);
				result.witnessValid = finite(result.firstPoint) && finite(result.secondPoint);
			}
			// Deep spine/box intersection establishes penetration, but a
			// distance-only algorithm cannot certify its recovery direction.
			return result;
		}

		Contact overlap(const OrientedBox &first, const Capsule &second)
		{
			return overlap(second, first).reversed();
		}

		Contact overlap(const OrientedBox &first, const OrientedBox &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			std::array<Vector, 15> axes;
			std::copy(first.axis.begin(), first.axis.end(), axes.begin());
			std::copy(second.axis.begin(), second.axis.end(), axes.begin() + 3);
			std::size_t next = 6;
			for (const auto &a : first.axis)
			{
				for (const auto &b : second.axis)
				{
					axes[next++] = a.cross(b);
				}
			}
			const auto delta = first.center - second.center;
			double minimum = std::numeric_limits<double>::infinity();
			Vector normal;
			for (auto axis : axes)
			{
				const double length = magnitude(axis);
				if (length == 0.0)
				{
					continue;
				}
				axis = axis / Vector{length, length, length};
				const double center = delta.dot(axis);
				const double depth = projectedRadius(first, axis) + projectedRadius(second, axis) - std::abs(center);
				if (!std::isfinite(depth))
				{
					return {Status::Indeterminate};
				}
				if (depth < 0.0)
				{
					return {Status::Separated};
				}
				if (depth < minimum)
				{
					minimum = depth;
					normal = center < 0.0 ? -axis : axis;
				}
			}
			// SAT gives a separating translation axis but not a contact manifold.
			return {minimum == 0.0 ? Status::Touching : Status::Penetrating, minimum, normal, {}, {}, true, true, false};
		}

		Contact overlap(const Sphere &first, const Triangle &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			const auto normal = triangleNormal(second);
			if (!normal)
			{
				return {Status::Indeterminate};
			}
			const auto closest = closestPoint(second, first.center, *normal);
			if (!closest)
			{
				return {Status::Indeterminate};
			}
			auto result = radialContact(first.center, first.radius, *closest, 0.0);
			if (result.overlaps() && !result.normalValid)
			{
				// A sphere centered on the triangle has two valid face
				// escape directions. Choose winding deterministically.
				result.normal = *normal;
				result.normalValid = true;
				result.penetration = first.radius;
				result.penetrationValid = true;
				result.firstPoint = first.center - multiply(*normal, first.radius);
				result.secondPoint = *closest;
				result.witnessValid = finite(result.firstPoint);
			}
			return result;
		}

		Contact overlap(const Capsule &first, const Triangle &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			if (first.spine.start == first.spine.end)
			{
				return overlap(Sphere{first.spine.start, first.radius}, second);
			}
			const auto normal = triangleNormal(second);
			if (!normal)
			{
				return {Status::Indeterminate};
			}
			const auto delta = first.spine.end - first.spine.start;
			const double length = magnitude(delta);
			if (!std::isfinite(length) || length == 0.0)
			{
				return {Status::Indeterminate};
			}
			const Ray ray(first.spine.start, delta, length);
			const auto crossing = RayIntersectionAlgorithm::intersect(ray, second);
			if (crossing.status == RayIntersection::Status::Hit)
			{
				// The capsule penetrates the surface. Recovering a capsule
				// whose spine crosses a face needs a signed recovery solver.
				return {Status::Penetrating};
			}
			if (crossing.status != RayIntersection::Status::Miss)
			{
				return {Status::Indeterminate};
			}
			PointPair best;
			for (const auto &point : {first.spine.start, first.spine.end})
			{
				const auto closest = closestPoint(second, point, *normal);
				if (!closest)
				{
					return {Status::Indeterminate};
				}
				best.consider(point, *closest);
			}
			const std::array<Segment, 3> edges{Segment{second.a, second.b}, Segment{second.b, second.c}, Segment{second.c, second.a}};
			for (const auto &edge : edges)
			{
				const auto pair = closestPair(first.spine, edge);
				if (!pair)
				{
					return {Status::Indeterminate};
				}
				best.consider(pair->first, pair->second);
			}
			if (!std::isfinite(best.distance))
			{
				return {Status::Indeterminate};
			}
			return radialContact(best.first, first.radius, best.second, 0.0);
		}

		Contact overlap(const OrientedBox &first, const Triangle &second)
		{
			if (!valid(first) || !valid(second))
			{
				return {Status::InvalidInput};
			}
			const auto faceNormal = triangleNormal(second);
			if (!faceNormal)
			{
				return {Status::Indeterminate};
			}
			const std::array<Vector, 3> points{second.a - first.center, second.b - first.center, second.c - first.center};
			const std::array<Vector, 3> edges{points[1] - points[0], points[2] - points[1], points[0] - points[2]};
			std::array<Vector, 13> axes;
			std::copy(first.axis.begin(), first.axis.end(), axes.begin());
			axes[3] = *faceNormal;
			std::size_t next = 4;
			for (const auto &axis : first.axis)
			{
				for (const auto &edge : edges)
				{
					const double length = magnitude(edge);
					if (length == 0.0 || !std::isfinite(length))
					{
						return {Status::Indeterminate};
					}
					axes[next++] = axis.cross(edge / Vector{length, length, length});
				}
			}
			double minimum = std::numeric_limits<double>::infinity();
			Vector normal;
			for (auto axis : axes)
			{
				const double length = magnitude(axis);
				if (length == 0.0)
				{
					continue;
				}
				axis = axis / Vector{length, length, length};
				const double a = points[0].dot(axis);
				const double b = points[1].dot(axis);
				const double c = points[2].dot(axis);
				const double radius = projectedRadius(first, axis);
				if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c) || !std::isfinite(radius))
				{
					return {Status::Indeterminate};
				}
				const double positive = radius + std::max({a, b, c});
				const double negative = radius - std::min({a, b, c});
				if (!std::isfinite(positive) || !std::isfinite(negative))
				{
					return {Status::Indeterminate};
				}
				if (positive < 0.0 || negative < 0.0)
				{
					return {Status::Separated};
				}
				const double depth = std::min(positive, negative);
				if (depth < minimum)
				{
					minimum = depth;
					normal = positive <= negative ? axis : -axis;
				}
			}
			return {minimum == 0.0 ? Status::Touching : Status::Penetrating, minimum, normal, {}, {}, true, true, false};
		}

		Contact overlap(const Triangle &first, const Sphere &second)
		{
			return overlap(second, first).reversed();
		}

		Contact overlap(const Triangle &first, const Capsule &second)
		{
			return overlap(second, first).reversed();
		}

		Contact overlap(const Triangle &first, const OrientedBox &second)
		{
			return overlap(second, first).reversed();
		}
	}
}
