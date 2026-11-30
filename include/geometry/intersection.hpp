#pragma once

#include <algorithm>
#include <array>
#include <cmath>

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
	}
}
