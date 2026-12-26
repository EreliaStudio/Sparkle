#include <cstdint>

#include <gtest/gtest.h>

#include "core/base/exception.hpp"
#include "core/geometry/grid_2d.hpp"

TEST(Grid2DTest, StoresElementsByCoordinateAndIteratesInRowMajorOrder)
{
	auto grid = spk::Grid2D<int>::obtain({2, 2});
	ASSERT_EQ(grid->count(), 4u);
	EXPECT_EQ(grid->size(), (spk::Vector2UInt{2, 2}));

	int next = 0;
	for (std::uint32_t y = 0; y < 2; ++y)
	{
		for (std::uint32_t x = 0; x < 2; ++x)
		{
			grid->at({x, y}) = next++;
		}
	}

	const spk::Vector2UInt expected[] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
	std::size_t index = 0;
	for (const auto &[position, value] : *grid)
	{
		ASSERT_LT(index, 4u);
		EXPECT_EQ(position, expected[index]);
		EXPECT_EQ(value, static_cast<int>(index));
		++index;
	}
	EXPECT_EQ(index, 4u);
}

TEST(Grid2DTest, RejectsInvalidDimensionsAndOutOfDomainAccess)
{
	EXPECT_THROW((void)spk::Grid2D<int>::obtain({0, 2}), spk::Exception);
	auto grid = spk::Grid2D<int>::obtain({2, 2});
	EXPECT_THROW((void)grid->at({2, 0}), spk::Exception);
}
