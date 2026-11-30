#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "geometry/ray.hpp"

namespace spk::Geometry
{
	struct Sphere
	{
		Vector center;
		double radius;
	};

	struct AxisAlignedBox
	{
		Vector minimum;
		Vector maximum;
	};

	struct Triangle
	{
		Vector a;
		Vector b;
		Vector c;
	};

	struct Capsule
	{
		Segment spine;
		double radius;
	};

	struct Plane
	{
		Vector point;
		Vector normal;
	};

	struct RayIntersection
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
		double distance = 0.0;
		Vector point{};
		Vector normal{};
		bool normalValid = false;
	};

	namespace RayIntersectionAlgorithm
	{
		[[nodiscard]] inline RayIntersection intersect(const Ray &ray, const Sphere &sphere)
		{
			using Status = RayIntersection::Status;
			if (!std::isfinite(sphere.center.x) || !std::isfinite(sphere.center.y) || !std::isfinite(sphere.center.z) || !std::isfinite(sphere.radius) || sphere.radius <= 0.0)
			{
				return {Status::InvalidInput};
			}
			const Vector offset = ray.origin() - sphere.center;
			const double length = std::hypot(offset.x, offset.y, offset.z);
			if (!std::isfinite(length))
			{
				return {Status::Indeterminate};
			}
			if (length < sphere.radius)
			{
				return {Status::InitialOverlap, 0.0, ray.origin()};
			}
			if (length == sphere.radius)
			{
				return {Status::Hit, 0.0, ray.origin(), offset / Vector{length, length, length}, true};
			}
			if (ray.distance() == 0.0)
			{
				return {Status::Miss};
			}

			// Scale local coordinates before evaluating the quadratic to avoid overflow.
			const Vector local = offset / Vector{length, length, length};
			const double radius = sphere.radius / length;
			if (radius == 0.0)
			{
				return {Status::Indeterminate};
			}
			const double projection = -local.dot(ray.direction());
			if (projection <= 0.0)
			{
				return {Status::Miss};
			}
			const Vector perpendicular = local.cross(ray.direction());
			const double perpendicularLength = std::hypot(perpendicular.x, perpendicular.y, perpendicular.z);
			if (perpendicularLength > radius)
			{
				return {Status::Miss};
			}
			const double discriminant = (radius - perpendicularLength) * (radius + perpendicularLength);
			const double denominator = projection + std::sqrt(discriminant);
			const double distance = (length - sphere.radius) * ((1.0 + radius) / denominator);
			if (!std::isfinite(distance) || distance < 0.0)
			{
				return {Status::Indeterminate};
			}
			if (distance > ray.distance())
			{
				return {Status::Miss};
			}
			const Vector point = ray.pointAt(distance);
			const Vector radial = offset + ray.direction() * Vector{distance, distance, distance};
			const double radialLength = std::hypot(radial.x, radial.y, radial.z);
			if (radialLength == 0.0 || !std::isfinite(radialLength) || !std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
			{
				return {Status::Indeterminate};
			}
			return {Status::Hit, distance, point, radial / Vector{radialLength, radialLength, radialLength}, true};
		}

		[[nodiscard]] inline RayIntersection intersect(const Ray &ray, const AxisAlignedBox &box)
		{
			using Status = RayIntersection::Status;
			const std::array<double, 3> minimum{box.minimum.x, box.minimum.y, box.minimum.z};
			const std::array<double, 3> maximum{box.maximum.x, box.maximum.y, box.maximum.z};
			const std::array<double, 3> origin{ray.origin().x, ray.origin().y, ray.origin().z};
			const std::array<double, 3> direction{ray.direction().x, ray.direction().y, ray.direction().z};
			bool inside = true;
			std::array<double, 3> boundaryNormal{};
			bool boundary = false;
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				if (!std::isfinite(minimum[axis]) || !std::isfinite(maximum[axis]) || minimum[axis] > maximum[axis])
				{
					return {Status::InvalidInput};
				}
				inside = inside && origin[axis] >= minimum[axis] && origin[axis] <= maximum[axis];
				if (!boundary && (origin[axis] == minimum[axis] || origin[axis] == maximum[axis]))
				{
					boundaryNormal[axis] = origin[axis] == minimum[axis] ? -1.0 : 1.0;
					boundary = true;
				}
			}
			if (inside)
			{
				if (boundary)
				{
					return {Status::Hit, 0.0, ray.origin(), {boundaryNormal[0], boundaryNormal[1], boundaryNormal[2]}, true};
				}
				return {Status::InitialOverlap, 0.0, ray.origin()};
			}
			double entry = 0.0;
			double exit = ray.distance();
			std::array<double, 3> normal{};
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				if (direction[axis] == 0.0)
				{
					if (origin[axis] < minimum[axis] || origin[axis] > maximum[axis])
					{
						return {Status::Miss};
					}
					continue;
				}
				double near = (minimum[axis] - origin[axis]) / direction[axis];
				double far = (maximum[axis] - origin[axis]) / direction[axis];
				if (!std::isfinite(near) || !std::isfinite(far))
				{
					return {Status::Indeterminate};
				}
				const double sign = direction[axis] > 0.0 ? -1.0 : 1.0;
				if (near > far)
				{
					std::swap(near, far);
				}
				if (near > entry)
				{
					entry = near;
					normal = {};
					normal[axis] = sign;
				}
				exit = std::min(exit, far);
				if (entry > exit)
				{
					return {Status::Miss};
				}
			}
			const Vector point = ray.pointAt(entry);
			if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
			{
				return {Status::Indeterminate};
			}
			return {Status::Hit, entry, point, {normal[0], normal[1], normal[2]}, normal[0] != 0.0 || normal[1] != 0.0 || normal[2] != 0.0};
		}

		[[nodiscard]] inline RayIntersection intersect(const Ray &ray, const Plane &plane)
		{
			using Status = RayIntersection::Status;
			const double length = std::hypot(plane.normal.x, plane.normal.y, plane.normal.z);
			if (!std::isfinite(length) || std::abs(length - 1.0) > 1e-12 || !std::isfinite(plane.point.x) || !std::isfinite(plane.point.y) || !std::isfinite(plane.point.z))
			{
				return {Status::InvalidInput};
			}
			const double numerator = (plane.point - ray.origin()).dot(plane.normal);
			const double denominator = ray.direction().dot(plane.normal);
			if (!std::isfinite(numerator))
			{
				return {Status::Indeterminate};
			}
			const Vector normal = denominator > 0.0 ? -plane.normal : plane.normal;
			if (numerator == 0.0)
			{
				return {Status::Hit, 0.0, ray.origin(), normal, true};
			}
			if (denominator == 0.0)
			{
				return {Status::Miss};
			}
			const double distance = numerator / denominator;
			if (!std::isfinite(distance))
			{
				return {Status::Indeterminate};
			}
			if (distance < 0.0 || distance > ray.distance())
			{
				return {Status::Miss};
			}
			const Vector point = ray.pointAt(distance);
			if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
			{
				return {Status::Indeterminate};
			}
			return {Status::Hit, distance, point, normal, true};
		}

		[[nodiscard]] inline RayIntersection intersect(const Ray &ray, const Triangle &triangle)
		{
			using Status = RayIntersection::Status;
			const auto finite = [](const Vector &v) {
				return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
			};
			if (!finite(triangle.a) || !finite(triangle.b) || !finite(triangle.c))
			{
				return {Status::InvalidInput};
			}
			const Vector ab = triangle.b - triangle.a;
			const Vector ac = triangle.c - triangle.a;
			const double scale = std::max({std::abs(ab.x), std::abs(ab.y), std::abs(ab.z), std::abs(ac.x), std::abs(ac.y), std::abs(ac.z)});
			if (scale == 0.0 || !std::isfinite(scale))
			{
				return {Status::Indeterminate};
			}
			const Vector e1 = ab / Vector{scale, scale, scale};
			const Vector e2 = ac / Vector{scale, scale, scale};
			const Vector cross = e1.cross(e2);
			const double length = std::hypot(cross.x, cross.y, cross.z);
			if (length <= 32.0 * std::numeric_limits<double>::epsilon())
			{
				return {Status::Indeterminate};
			}
			const Vector normal = cross / Vector{length, length, length};
			const Vector localOrigin = (ray.origin() - triangle.a) / Vector{scale, scale, scale};
			if (!finite(localOrigin))
			{
				return {Status::Indeterminate};
			}
			const double numerator = -localOrigin.dot(normal);
			const double denominator = ray.direction().dot(normal);
			if (!std::isfinite(numerator))
			{
				return {Status::Indeterminate};
			}
			if (denominator == 0.0 && numerator != 0.0)
			{
				return {Status::Miss};
			}
			if (denominator == 0.0)
			{
				// Coplanar rays are clipped against the three oriented edge
				// half-planes, including segment endpoints and grazing edges.
				const std::array<Vector, 3> starts{Vector{}, e1, e2};
				const std::array<Vector, 3> edges{e1, e2 - e1, -e2};
				double entry = 0.0;
				double exit = ray.distance() / scale;
				if (!std::isfinite(exit))
				{
					return {Status::Indeterminate};
				}
				for (std::size_t edge = 0; edge < 3; ++edge)
				{
					const double offset = edges[edge].cross(localOrigin - starts[edge]).dot(normal);
					const double velocity = edges[edge].cross(ray.direction()).dot(normal);
					if (!std::isfinite(offset) || !std::isfinite(velocity))
					{
						return {Status::Indeterminate};
					}
					if (velocity == 0.0)
					{
						if (offset < 0.0)
						{
							return {Status::Miss};
						}
						continue;
					}
					const double boundary = -offset / velocity;
					if (!std::isfinite(boundary))
					{
						return {Status::Indeterminate};
					}
					if (velocity > 0.0)
					{
						entry = std::max(entry, boundary);
					}
					else
					{
						exit = std::min(exit, boundary);
					}
					if (entry > exit)
					{
						return {Status::Miss};
					}
				}
				const double distance = entry * scale;
				const auto point = ray.pointAt(distance);
				if (!std::isfinite(distance) || !finite(point))
				{
					return {Status::Indeterminate};
				}
				return {Status::Hit, distance, point, normal, true};
			}
			const double localDistance = numerator / denominator;
			const double distance = localDistance * scale;
			if (!std::isfinite(distance))
			{
				return {Status::Indeterminate};
			}
			if (distance < 0.0 || distance > ray.distance())
			{
				return {Status::Miss};
			}
			const Vector localPoint = localOrigin + ray.direction() * Vector{localDistance, localDistance, localDistance};
			const double edgeAB = e1.cross(localPoint).dot(normal);
			const double edgeBC = (e2 - e1).cross(localPoint - e1).dot(normal);
			const double edgeCA = (-e2).cross(localPoint - e2).dot(normal);
			if (!std::isfinite(edgeAB) || !std::isfinite(edgeBC) || !std::isfinite(edgeCA))
			{
				return {Status::Indeterminate};
			}
			const double edgeMinimum = std::min({edgeAB, edgeBC, edgeCA});
			if (edgeMinimum < -32.0 * std::numeric_limits<double>::epsilon())
			{
				return {Status::Miss};
			}
			if (edgeMinimum < 0.0)
			{
				return {Status::Indeterminate};
			}
			const Vector point = ray.pointAt(distance);
			if (!finite(point))
			{
				return {Status::Indeterminate};
			}
			return {Status::Hit, distance, point, denominator > 0.0 ? -normal : normal, true};
		}

		[[nodiscard]] inline RayIntersection intersect(const Ray &ray, const Capsule &capsule)
		{
			using Status = RayIntersection::Status;
			const auto finite = [](const Vector &v) {
				return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
			};
			if (!finite(capsule.spine.start) || !finite(capsule.spine.end) || !std::isfinite(capsule.radius) || capsule.radius <= 0.0)
			{
				return {Status::InvalidInput};
			}
			const Vector spine = capsule.spine.end - capsule.spine.start;
			const double length = std::hypot(spine.x, spine.y, spine.z);
			if (!std::isfinite(length))
			{
				return {Status::Indeterminate};
			}
			if (length == 0.0)
			{
				return intersect(ray, Sphere{capsule.spine.start, capsule.radius});
			}
			const Vector axis = spine / Vector{length, length, length};
			const Vector offset = ray.origin() - capsule.spine.start;
			const double axial = offset.dot(axis);
			if (!std::isfinite(axial))
			{
				return {Status::Indeterminate};
			}
			const double closest = std::clamp(axial, 0.0, length);
			const Vector radial = offset - axis * Vector{closest, closest, closest};
			const double radialLength = std::hypot(radial.x, radial.y, radial.z);
			if (!std::isfinite(radialLength))
			{
				return {Status::Indeterminate};
			}
			if (radialLength < capsule.radius)
			{
				return {Status::InitialOverlap, 0.0, ray.origin()};
			}
			if (radialLength == capsule.radius)
			{
				return {Status::Hit, 0.0, ray.origin(), radial / Vector{radialLength, radialLength, radialLength}, true};
			}

			// A capsule is the union of a finite cylinder and its end spheres.
			// From outside that union the earliest entry is the earliest valid
			// sphere entry or cylinder side entry; flat cap entries are covered
			// by the spheres. Work in a local radial plane for the side test.
			RayIntersection best{Status::Miss};
			bool unresolved = false;
			const auto consider = [&](const RayIntersection &candidate) {
				if (candidate.status == Status::Hit && (best.status != Status::Hit || candidate.distance < best.distance))
				{
					best = candidate;
				}
				else if (candidate.status != Status::Hit && candidate.status != Status::Miss)
				{
					unresolved = true;
				}
			};
			consider(intersect(ray, Sphere{capsule.spine.start, capsule.radius}));
			consider(intersect(ray, Sphere{capsule.spine.end, capsule.radius}));

			const double axialVelocity = ray.direction().dot(axis);
			const Vector radialDirection = ray.direction() - axis * Vector{axialVelocity, axialVelocity, axialVelocity};
			const Vector radialOrigin = offset - axis * Vector{axial, axial, axial};
			const double speed = std::hypot(radialDirection.x, radialDirection.y, radialDirection.z);
			const double radialDistance = ray.distance() * speed;
			if (!std::isfinite(speed) || !std::isfinite(radialDistance) || !finite(radialOrigin))
			{
				return {Status::Indeterminate};
			}
			if (speed > 0.0 && radialDistance > 0.0)
			{
				const Ray radialRay(radialOrigin, radialDirection, radialDistance);
				const auto candidate = intersect(radialRay, Sphere{{}, capsule.radius});
				if (candidate.status == Status::Hit)
				{
					const double distance = candidate.distance / speed;
					const double height = axial + distance * axialVelocity;
					if (!std::isfinite(distance) || !std::isfinite(height))
					{
						unresolved = true;
					}
					else if (distance <= ray.distance() && height >= 0.0 && height <= length)
					{
						consider({Status::Hit, distance, ray.pointAt(distance), candidate.normal, true});
					}
				}
				else if (candidate.status == Status::InvalidInput || candidate.status == Status::Indeterminate)
				{
					unresolved = true;
				}
			}
			if (unresolved || (best.status == Status::Hit && !finite(best.point)))
			{
				return {Status::Indeterminate};
			}
			return best;
		}
	}
}
