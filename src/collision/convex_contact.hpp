#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <type_traits>

#include "collision/collision_geometry.hpp"
#include "collision/constants.hpp"
#include "math/matrix.hpp"

namespace spk::ConvexContact
{
	using D = TVector3<double>;

	inline D times(const D &v, double s)
	{
		return {v.x * s, v.y * s, v.z * s};
	}

	// Support of the affine image: transform the direction by A^T.
	template <typename TShape>
	inline D support(const TShape &shape, const Matrix4x4 &m, const D &d)
	{
		const D local{D{m[0][0], m[0][1], m[0][2]}.dot(d), D{m[1][0], m[1][1], m[1][2]}.dot(d), D{m[2][0], m[2][1], m[2][2]}.dot(d)};
		using T = std::decay_t<TShape>;
		D p(shape.center);
		if constexpr (std::is_same_v<T, CollisionGeometry::Box>)
		{
			p += D{std::copysign(shape.size.x * 0.5, local.x), std::copysign(shape.size.y * 0.5, local.y), std::copysign(shape.size.z * 0.5, local.z)};
		}
		else
		{
			const double length = local.length();
			if (length > 0)
			{
				p += times(local, shape.radius / length);
			}
			if constexpr (std::is_same_v<T, CollisionGeometry::Capsule>)
			{
				p.y += std::copysign(shape.halfSegmentLength, local.y);
			}
		}
		return {
			m[0][0] * p.x + m[1][0] * p.y + m[2][0] * p.z + m[3][0],
			m[0][1] * p.x + m[1][1] * p.y + m[2][1] * p.z + m[3][1],
			m[0][2] * p.x + m[1][2] * p.y + m[2][2] * p.z + m[3][2]};
	}

	// Find the closest point of a simplex by examining its nonempty faces.
	// Singular faces are skipped; their lower-dimensional faces are included.
	inline D reduce(std::array<D, 4> &points, std::size_t &count, std::array<double, 4> *weights = nullptr, unsigned *selected = nullptr)
	{
		double best = std::numeric_limits<double>::infinity();
		D closest{};
		unsigned bestMask = 1;
		std::array<double, 4> bestWeights{1, 0, 0, 0};
		// Vertices and segments have closed-form closest points. Keep the
		// original face order and strict tie-breaking; higher simplices
		// retain the general face enumeration below.
		if (count == 1 || count == 2)
		{
			closest = points[0];
			best = closest.dot(closest);
			if (count == 2)
			{
				const double other = points[1].dot(points[1]);
				if (other < best)
				{
					best = other;
					closest = points[1];
					bestMask = 2;
					bestWeights = {0, 1, 0, 0};
				}
				const D edge = points[1] - points[0];
				const double denominator = edge.dot(edge);
				if (denominator != 0)
				{
					const double weight = -edge.dot(points[0]) / denominator;
					const D candidate = points[0] + times(edge, weight);
					if (weight >= 0 && weight <= 1 && candidate.dot(candidate) < best)
					{
						closest = candidate;
						bestMask = 3;
						bestWeights = {1 - weight, weight, 0, 0};
					}
				}
			}
			if (weights != nullptr)
			{
				*weights = bestWeights;
			}
			if (selected != nullptr)
			{
				*selected = bestMask;
			}
			if (bestMask == 2)
			{
				points[0] = points[1];
			}
			count = bestMask == 3 ? 2 : 1;
			return closest;
		}
		for (unsigned mask = 1; mask < (1u << count); ++mask)
		{
			std::array<D, 4> face{};
			std::size_t n = 0;
			for (std::size_t i = 0; i < count; ++i)
			{
				if ((mask & (1u << i)) != 0)
				{
					face[n++] = points[i];
				}
			}
			std::array<D, 3> edges{};
			double matrix[3][4]{};
			const std::size_t k = n - 1;
			for (std::size_t i = 0; i < k; ++i)
			{
				edges[i] = face[i + 1] - face[0];
			}
			for (std::size_t i = 0; i < k; ++i)
			{
				for (std::size_t j = 0; j < k; ++j)
				{
					matrix[i][j] = edges[i].dot(edges[j]);
				}
				matrix[i][k] = -edges[i].dot(face[0]);
			}
			bool valid = true;
			for (std::size_t i = 0; i < k; ++i)
			{
				std::size_t pivot = i;
				for (std::size_t j = i + 1; j < k; ++j)
				{
					if (std::abs(matrix[j][i]) > std::abs(matrix[pivot][i]))
					{
						pivot = j;
					}
				}
				if (matrix[pivot][i] == 0)
				{
					valid = false;
					break;
				}
				for (std::size_t j = 0; j <= k; ++j)
				{
					std::swap(matrix[i][j], matrix[pivot][j]);
				}
				const double divisor = matrix[i][i];
				for (std::size_t j = i; j <= k; ++j)
				{
					matrix[i][j] /= divisor;
				}
				for (std::size_t row = 0; row < k; ++row)
				{
					if (row != i)
					{
						const double factor = matrix[row][i];
						for (std::size_t j = i; j <= k; ++j)
						{
							matrix[row][j] -= factor * matrix[i][j];
						}
					}
				}
			}
			if (!valid)
			{
				continue;
			}
			D candidate = face[0];
			double sum = 0;
			for (std::size_t i = 0; i < k; ++i)
			{
				const double weight = matrix[i][k];
				valid &= weight >= 0;
				sum += weight;
				candidate += times(edges[i], weight);
			}
			if (valid && sum <= 1 && candidate.dot(candidate) < best)
			{
				best = candidate.dot(candidate);
				closest = candidate;
				bestMask = mask;
				bestWeights = {};
				std::size_t faceIndex = 0;
				for (std::size_t i = 0; i < count; ++i)
				{
					if ((mask & (1u << i)) != 0)
					{
						bestWeights[i] = faceIndex == 0 ? 1 - sum : matrix[faceIndex - 1][k];
						++faceIndex;
					}
				}
			}
		}
		if (weights != nullptr)
		{
			*weights = bestWeights;
		}
		if (selected != nullptr)
		{
			*selected = bestMask;
		}
		std::size_t size = 0;
		for (std::size_t i = 0; i < count; ++i)
		{
			if ((bestMask & (1u << i)) != 0)
			{
				points[size++] = points[i];
			}
		}
		count = size;
		return closest;
	}

	// GJK distance test, inclusive of tangency within numeric tolerance.
	// Nonconvergence is not a reported collision.
	template <typename TDifference>
	inline bool intersects(TDifference difference)
	{
		std::array<D, 4> simplex{};
		simplex[0] = difference({1, 0, 0});
		std::size_t count = 1;
		D closest = simplex[0];
		double scale = (std::max)(1.0, closest.length());
		for (int iteration = 0; iteration < ::spk::Collision::Constants::GjkIntersectionMaxIterations; ++iteration)
		{
			const double tolerance = ::spk::Collision::Constants::GjkIntersectionRelativeTolerance * scale;
			const double distance = closest.length();
			if (distance <= tolerance)
			{
				return true;
			}
			const D next = difference(times(closest, -1.0 / distance));
			scale = (std::max)(scale, next.length());
			if (next.dot(closest) > tolerance * distance)
			{
				return false;
			}
			if (count == simplex.size())
			{
				return false;
			}
			const auto end = simplex.begin() + static_cast<std::ptrdiff_t>(count);
			if (std::find(simplex.begin(), end, next) != end)
			{
				return false;
			}
			simplex[count++] = next;
			closest = reduce(simplex, count);
		}
		return closest.length() <= ::spk::Collision::Constants::GjkIntersectionRelativeTolerance * scale;
	}
}
