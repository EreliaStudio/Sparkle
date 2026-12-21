#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <optional>
#include <vector>

#include "mesh_fixtures.hpp"
#include "simulation/collision/shape_cast.hpp"

namespace sparkle_test::collision
{
	using spk::ShapeCasting::Point;

	struct MeridianPoint
	{
		double y;
		double x;
	};

	// The round fixtures have their widest X extent in the Z=0 meridian.
	// Its positive profile follows the connected cardinal mesh vertices.
	inline std::vector<MeridianPoint> positiveMeridian(const spk::Geometry::Mesh &mesh, double offsetY = 0)
	{
		std::vector<MeridianPoint> profile;
		for (const auto &vertex : mesh.vertices())
		{
			if (vertex.z == 0 && vertex.x >= 0)
			{
				profile.push_back({vertex.y + offsetY, vertex.x});
			}
		}
		std::ranges::sort(profile, {}, &MeridianPoint::y);
		return profile;
	}

	inline std::optional<double> meridianExtent(const std::vector<MeridianPoint> &profile, double y)
	{
		const auto upper = std::ranges::lower_bound(profile, y, {}, &MeridianPoint::y);
		if (upper == profile.end())
		{
			return std::nullopt;
		}
		if (upper->y == y)
		{
			return upper->x;
		}
		if (upper == profile.begin())
		{
			return std::nullopt;
		}
		const auto &lower = *std::prev(upper);
		return std::lerp(lower.x, upper->x, (y - lower.y) / (upper->y - lower.y));
	}

	// Between profile vertices the horizontal reach is linear in Y, so
	// its maximum occurs at a vertex of either overlapping profile.
	inline std::optional<double> meridianSweep(const std::vector<MeridianPoint> &source, const std::vector<MeridianPoint> &target, double separation)
	{
		std::optional<double> distance;
		const auto visit = [&](const auto &vertices, const auto &other) {
			for (const auto &point : vertices)
			{
				if (const auto extent = meridianExtent(other, point.y))
				{
					const double candidate = separation - point.x - *extent;
					if (!distance || candidate < *distance)
					{
						distance = candidate;
					}
				}
			}
		};
		visit(source, target);
		visit(target, source);
		return distance;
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
