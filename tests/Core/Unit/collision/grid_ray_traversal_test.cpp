#include "src/collision/grid_ray_traversal.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <map>
#include <random>
#include <vector>

namespace
{
	using Traversal = spk::Voxel::GridRayTraversal;
	using Cell = Traversal::Cell;
	using Interval = Traversal::Interval;
	using Point = Traversal::Point;
	using Dimensions = Traversal::Dimensions;
	using Hits = std::map<Cell, Interval>;

	// Independent exhaustive closed-cell slab oracle: no grid stepping.
	Hits oracle(const Point &origin, const Point &direction, Dimensions size, double length)
	{
		Hits result;
		for (std::int64_t x = 0; x < size[0]; ++x)
		{
			for (std::int64_t y = 0; y < size[1]; ++y)
			{
				for (std::int64_t z = 0; z < size[2]; ++z)
				{
					const Cell cell{x, y, z};
					double entry = 0;
					double exit = length;
					bool valid = true;
					for (std::size_t axis = 0; axis < 3; ++axis)
					{
						if (direction[axis] == 0)
						{
							valid &= origin[axis] >= cell[axis] && origin[axis] <= cell[axis] + 1;
						}
						else
						{
							const auto a = (cell[axis] - origin[axis]) / direction[axis];
							const auto b = (cell[axis] + 1 - origin[axis]) / direction[axis];
							entry = (std::max)(entry, (std::min)(a, b));
							exit = (std::min)(exit, (std::max)(a, b));
						}
					}
					if (valid && entry <= exit)
					{
						result.emplace(cell, Interval{entry, exit});
					}
				}
			}
		}
		return result;
	}

	void check(const Point &origin, const Point &direction, Dimensions size, double length)
	{
		const auto expected = oracle(origin, direction, size, length);
		Hits actual;
		double last = 0;
		EXPECT_TRUE(Traversal::visit(origin, direction, size, length, [&](const Cell &cell, Interval interval) {
			EXPECT_GE(interval.entry, last);
			EXPECT_LE(interval.entry, interval.exit);
			EXPECT_TRUE(actual.emplace(cell, interval).second);
			last = interval.entry;
			return true;
		}));
		ASSERT_EQ(actual.size(), expected.size());
		for (const auto &[cell, interval] : expected)
		{
			const auto found = actual.find(cell);
			ASSERT_NE(found, actual.end());
			EXPECT_DOUBLE_EQ(found->second.entry, interval.entry);
			EXPECT_DOUBLE_EQ(found->second.exit, interval.exit);
		}
	}
}

TEST(GridRayTraversalTest, AxesAndNegativeDirections)
{
	for (std::size_t axis = 0; axis < 3; ++axis)
	{
		Point origin{1.5, 1.5, 1.5};
		Point direction{};
		origin[axis] = -2;
		direction[axis] = 2;
		check(origin, direction, {4, 4, 4}, 4);
		origin[axis] = 6;
		direction[axis] = -2;
		check(origin, direction, {4, 4, 4}, 4);
	}
}

TEST(GridRayTraversalTest, ClosedFacesEdgesCornersAndEndpoints)
{
	check({-1, 1, 1}, {1, 0, 0}, {3, 3, 3}, 4);
	check({-1, -1, -1}, {1, 1, 1}, {3, 3, 3}, 4);
	check({4, 4, 4}, {-1, -1, -1}, {3, 3, 3}, 4);
	check({1, 1, 1}, {-1, 1, 0}, {3, 3, 3}, 2);
	check({1, 1, 1}, {1, 1, 1}, {3, 3, 3}, 0);
	check({-1, 0, 3}, {1, 0, 0}, {3, 3, 3}, 4);
	check({-1, 1, 0}, {1, -1, 0}, {3, 3, 3}, 4);
	check({-1, 1.5, 1.5}, {1, 0, 0}, {3, 3, 3}, 0.5);
	check({-1, 1.5, 1.5}, {1, 0, 0}, {3, 3, 3}, 2);
}

TEST(GridRayTraversalTest, SeededExhaustiveOracle)
{
	std::mt19937 random(62001);
	std::uniform_int_distribution<int> position(-16, 32);
	std::uniform_int_distribution<int> velocity(-8, 8);
	std::uniform_int_distribution<int> duration(0, 40);
	for (int sample = 0; sample < 3000; ++sample)
	{
		SCOPED_TRACE(sample);
		Point origin{}, direction{};
		for (std::size_t axis = 0; axis < 3; ++axis)
		{
			origin[axis] = position(random) / 4.0;
			direction[axis] = velocity(random) / 4.0;
		}
		if (direction == Point{})
		{
			direction[0] = 1;
		}
		check(origin, direction, {5, 4, 6}, duration(random) / 4.0);
	}
}

TEST(GridRayTraversalTest, EarlyTerminationAndEmptyGrid)
{
	int visited = 0;
	EXPECT_FALSE(Traversal::visit({-1, 0.5, 0.5}, {1, 0, 0}, {100, 1, 1}, 101, [&](const Cell &cell, Interval interval) {
		EXPECT_EQ(cell, (Cell{0, 0, 0}));
		EXPECT_DOUBLE_EQ(interval.entry, 1);
		++visited;
		return false;
	}));
	EXPECT_EQ(visited, 1);
	EXPECT_TRUE(Traversal::visit({0, 0, 0}, {1, 0, 0}, {0, 1, 1}, 10, [&](const Cell &, Interval) {
		++visited;
		return true;
	}));
	EXPECT_EQ(visited, 1);
}
