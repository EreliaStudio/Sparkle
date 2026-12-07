#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "collision/shape_cast.hpp"
#include "mesh_fixtures.hpp"

namespace sparkle_test::collision
{
	using spk::ShapeCasting::Point;

	struct RoundedCore
	{
		spk::Geometry::Mesh shape;
		Point half;
		double radius;
	};

	inline const std::array<RoundedCore, 3> Cores{{
		{sparkle_test::collision::Box{{}, {1, 1.5f, 2}}, {0.5, 0.75, 1}, 0},
		{sparkle_test::collision::Sphere{{}, 0.5f}, {}, 0.5},
		{sparkle_test::collision::Capsule{{}, 0.375f, 0.75f}, {0, 0.75, 0}, 0.375},
	}};

	// The Minkowski sum of axis-aligned box/segment/point cores is a box.
	// Its signed distance minus the combined rounding radius is exact.
	inline double signedDistance(const RoundedCore &a, const RoundedCore &b, const Point &offset)
	{
		const auto half = a.half + b.half;
		const Point q{std::abs(offset.x) - half.x, std::abs(offset.y) - half.y, std::abs(offset.z) - half.z};
		const Point outside{(std::max)(0.0, q.x), (std::max)(0.0, q.y), (std::max)(0.0, q.z)};
		return outside.length() + (std::min)(0.0, (std::max)({q.x, q.y, q.z})) - a.radius - b.radius;
	}

	// Independent projection oracle for two boxes rotated about Z. Their
	// five separating axes are the four in-plane face normals and Z.
	inline std::optional<double> planarBoxSweep(const sparkle_test::collision::Box &a, const spk::Matrix4x4 &ma, const sparkle_test::collision::Box &b, const spk::Matrix4x4 &mb, const Point &motion)
	{
		const auto column = [](const spk::Matrix4x4 &m, std::size_t i) {
			return Point{m[i][0], m[i][1], m[i][2]};
		};
		const std::array<Point, 3> ea{column(ma, 0), column(ma, 1), column(ma, 2)};
		const std::array<Point, 3> eb{column(mb, 0), column(mb, 1), column(mb, 2)};
		const Point delta = column(ma, 3) - column(mb, 3);
		const std::array<Point, 5> axes{ea[0], ea[1], eb[0], eb[1], Point{0, 0, 1}};
		double entry = 0, exit = 1;
		for (const auto &axis : axes)
		{
			double extent = 0;
			for (std::size_t i = 0; i < 3; ++i)
			{
				extent += 0.5 * (a.size.data[i] * std::abs(axis.dot(ea[i])) + b.size.data[i] * std::abs(axis.dot(eb[i])));
			}
			const double origin = delta.dot(axis), velocity = motion.dot(axis);
			if (velocity == 0)
			{
				if (std::abs(origin) > extent)
				{
					return std::nullopt;
				}
				continue;
			}
			double first = (-extent - origin) / velocity, last = (extent - origin) / velocity;
			if (first > last)
			{
				std::swap(first, last);
			}
			entry = (std::max)(entry, first);
			exit = (std::min)(exit, last);
			if (entry > exit)
			{
				return std::nullopt;
			}
		}
		return entry;
	}

	// General full-rank affine parallelepipeds: 3 face normals from each
	// solid and 9 edge-cross-edge axes. Independent interval clipping.
	inline std::optional<double> affineBoxSweep(const sparkle_test::collision::Box &a, const spk::Matrix4x4 &ma, const sparkle_test::collision::Box &b, const spk::Matrix4x4 &mb, const Point &motion)
	{
		const auto column = [](const spk::Matrix4x4 &m, std::size_t i) {
			return Point{m[i][0], m[i][1], m[i][2]};
		};
		const std::array<Point, 3> ea{column(ma, 0), column(ma, 1), column(ma, 2)};
		const std::array<Point, 3> eb{column(mb, 0), column(mb, 1), column(mb, 2)};
		const auto center = [&](const sparkle_test::collision::Box &box, const spk::Matrix4x4 &matrix) {
			Point result = column(matrix, 3);
			for (std::size_t i = 0; i < 3; ++i)
			{
				const double value = box.center.data[i];
				result += column(matrix, i) * Point{value, value, value};
			}
			return result;
		};
		const Point delta = center(a, ma) - center(b, mb);
		double entry = 0, exit = 1;
		const auto clip = [&](const Point &axis) {
			const double length = axis.length();
			if (length == 0)
			{
				return true;
			}
			const Point n = axis / Point{length, length, length};
			double extent = 0;
			for (std::size_t i = 0; i < 3; ++i)
			{
				extent += 0.5 * (a.size.data[i] * std::abs(n.dot(ea[i])) + b.size.data[i] * std::abs(n.dot(eb[i])));
			}
			const double origin = delta.dot(n), velocity = motion.dot(n);
			if (velocity == 0)
			{
				return std::abs(origin) <= extent;
			}
			double first = (-extent - origin) / velocity, last = (extent - origin) / velocity;
			if (first > last)
			{
				std::swap(first, last);
			}
			entry = (std::max)(entry, first);
			exit = (std::min)(exit, last);
			return entry <= exit;
		};
		for (std::size_t i = 0; i < 3; ++i)
		{
			if (!clip(ea[(i + 1) % 3].cross(ea[(i + 2) % 3])) || !clip(eb[(i + 1) % 3].cross(eb[(i + 2) % 3])))
			{
				return std::nullopt;
			}
			for (std::size_t j = 0; j < 3; ++j)
			{
				if (!clip(ea[i].cross(eb[j])))
				{
					return std::nullopt;
				}
			}
		}
		return entry;
	}

	inline spk::Geometry::Mesh wallWithOpening(bool reverseWinding = false)
	{
		spk::Geometry::Mesh::Builder builder;
		for (const float bottom : {-3.0f, 1.0f})
		{
			const auto a = builder.addVertex({0, bottom, -2});
			const auto b = builder.addVertex({0, bottom + 2, -2});
			const auto c = builder.addVertex({0, bottom + 2, 2});
			const auto d = builder.addVertex({0, bottom, 2});
			if (reverseWinding)
			{
				builder.addTriangle(a, c, b);
				builder.addTriangle(a, d, c);
			}
			else
			{
				builder.addTriangle(a, b, c);
				builder.addTriangle(a, c, d);
			}
		}
		return std::move(builder).build();
	}
}
