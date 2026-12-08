#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>

namespace spk::Voxel
{
	// Internal grid traversal. The direction is deliberately not normalized:
	// inverse-transforming a world ray preserves its world-distance parameter.
	class GridRayTraversal
	{
	public:
		using Point = std::array<double, 3>;
		using Dimensions = std::array<std::uint32_t, 3>;
		using Cell = std::array<std::int64_t, 3>;

		struct Interval
		{
			double entry;
			double exit;
		};

	private:
		static std::optional<Interval> _clip(const Point &origin, const Point &direction, const Cell &minimum, const Cell &maximum, double length)
		{
			Interval result{0, length};
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				if (direction[axis] == 0)
				{
					if (origin[axis] < minimum[axis] || origin[axis] > maximum[axis])
					{
						return std::nullopt;
					}
					continue;
				}
				double a = (minimum[axis] - origin[axis]) / direction[axis];
				double b = (maximum[axis] - origin[axis]) / direction[axis];
				if (a > b)
				{
					std::swap(a, b);
				}
				result.entry = (std::max)(result.entry, a);
				result.exit = (std::min)(result.exit, b);
				if (result.entry > result.exit)
				{
					return std::nullopt;
				}
			}
			return result;
		}

	public:
		// Closed-cell supercover, in nondecreasing entry order. Cells touched only
		// at a face, edge, corner or the ray endpoint are included, once each.
		// Return false from the visitor to stop; true means traversal completed.
		template <typename TVisitor>
		static bool visit(const Point &origin, const Point &direction, const Dimensions &dimensions, double length, TVisitor &&visitor)
		{
			if (!std::isfinite(length) || length < 0)
			{
				throw std::invalid_argument("Grid ray length must be finite and nonnegative");
			}
			Cell upper{};
			bool nonzero = false;
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				if (!std::isfinite(origin[axis]) || !std::isfinite(direction[axis]))
				{
					throw std::invalid_argument("Grid ray must be finite");
				}
				nonzero |= direction[axis] != 0;
				upper[axis] = dimensions[axis];
			}
			if (!nonzero)
			{
				throw std::invalid_argument("Grid ray direction must be nonzero");
			}
			if (dimensions[0] == 0 || dimensions[1] == 0 || dimensions[2] == 0)
			{
				return true;
			}
			const auto interval = _clip(origin, direction, {}, upper, length);
			if (!interval)
			{
				return true;
			}

			Cell cell{}, step{};
			Point crossing{};
			const double infinity = std::numeric_limits<double>::infinity();
			const auto updateCrossing = [&](std::size_t axis) {
				crossing[axis] = step[axis] == 0 ? infinity :
					(cell[axis] + (step[axis] > 0 ? 1 : 0) - origin[axis]) / direction[axis];
			};
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				const double position = std::clamp(std::fma(direction[axis], interval->entry, origin[axis]), 0.0, static_cast<double>(upper[axis]));
				cell[axis] = (std::min)(static_cast<std::int64_t>(std::floor(position)), upper[axis] - 1);
				step[axis] = (direction[axis] > 0) - (direction[axis] < 0);
				updateCrossing(axis);
			}

			// Check only a bounded neighborhood at the clipped start. Subsequent
			// visits come exclusively from incrementally crossed grid planes.
			const auto emit = [&](const Cell &candidate, double entry) {
				Cell maximum{};
				for (std::size_t axis = 0; axis < 3; ++axis)
				{
					if (candidate[axis] < 0 || candidate[axis] >= upper[axis])
					{
						return true;
					}
					maximum[axis] = candidate[axis] + 1;
				}
				const auto hit = _clip(origin, direction, candidate, maximum, length);
				return !hit || hit->entry != entry || visitor(candidate, *hit);
			};
			for (std::int64_t x = -1; x <= 1; ++x)
			{
				for (std::int64_t y = -1; y <= 1; ++y)
				{
					for (std::int64_t z = -1; z <= 1; ++z)
					{
						if (!emit({cell[0] + x, cell[1] + y, cell[2] + z}, interval->entry))
						{
							return false;
						}
					}
				}
			}
			if (interval->entry == interval->exit)
			{
				return true;
			}

			// Select the cell immediately after the starting event, including
			// the negative-direction convention at an integer plane.
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				if (step[axis] != 0 && crossing[axis] <= interval->entry)
				{
					cell[axis] += step[axis];
					updateCrossing(axis);
				}
			}

			while (true)
			{
				const double event = (std::min)({crossing[0], crossing[1], crossing[2]});
				if (event > interval->exit)
				{
					return true;
				}
				Cell alternative = cell;
				for (std::size_t axis = 0; axis < 3; ++axis)
				{
					if (crossing[axis] == event)
					{
						alternative[axis] += step[axis];
					}
					else if (step[axis] == 0 && origin[axis] == static_cast<double>(cell[axis]))
					{
						// A ray lying on an internal plane occupies both lanes.
						--alternative[axis];
					}
				}
				for (unsigned mask = 0; mask < 8; ++mask)
				{
					Cell candidate = cell;
					bool unique = true;
					for (std::size_t axis = 0; axis < 3; ++axis)
					{
						if ((mask & (1U << axis)) != 0)
						{
							if (alternative[axis] == cell[axis])
							{
								unique = false;
								break;
							}
							candidate[axis] = alternative[axis];
						}
					}
					if (unique && !emit(candidate, event))
					{
						return false;
					}
				}
				if (event == interval->exit)
				{
					return true;
				}
				for (std::size_t axis = 0; axis < 3; ++axis)
				{
					if (crossing[axis] == event)
					{
						cell[axis] += step[axis];
						if (cell[axis] < 0 || cell[axis] >= upper[axis])
						{
							return true;
						}
						updateCrossing(axis);
					}
				}
			}
		}
	};
}
