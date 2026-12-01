#include <gtest/gtest.h>

#include <limits>

#include "geometry/axis_aligned_box.hpp"

namespace
{
	using Box = spk::Geometry::AxisAlignedBox;
}

TEST(AxisAlignedBoxTest, DefaultAndDegenerateBoundsAreValid)
{
	EXPECT_TRUE(Box{}.isValid());
	const Box point{{2, 3, 4}, {2, 3, 4}};
	EXPECT_TRUE(point.isValid());
	EXPECT_DOUBLE_EQ(point.surfaceArea(), 0.0);
}

TEST(AxisAlignedBoxTest, InvertedAndNonFiniteBoundsAreInvalid)
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float infinity = std::numeric_limits<float>::infinity();
	const Box inverted{{1, 0, 0}, {0, 1, 1}};
	const Box nonFinite{{0, 0, 0}, {infinity, 1, 1}};
	const Box notANumber{{0, nan, 0}, {1, 1, 1}};
	EXPECT_FALSE(inverted.isValid());
	EXPECT_FALSE(nonFinite.isValid());
	EXPECT_FALSE(notANumber.isValid());
}

TEST(AxisAlignedBoxTest, ClosedBoundsOverlapAtFacesEdgesAndCorners)
{
	const Box unit{{0, 0, 0}, {1, 1, 1}};
	EXPECT_TRUE(unit.overlaps({{1, 0, 0}, {2, 1, 1}}));
	EXPECT_TRUE(unit.overlaps({{1, 1, 0}, {2, 2, 1}}));
	EXPECT_TRUE(unit.overlaps({{1, 1, 1}, {2, 2, 2}}));
	EXPECT_FALSE(unit.overlaps({{1.01f, 0, 0}, {2, 1, 1}}));
	EXPECT_FALSE(unit.overlaps({{0, 2, 0}, {1, 3, 1}}));
	EXPECT_FALSE(unit.overlaps({{0, 0, 2}, {1, 1, 3}}));
}

TEST(AxisAlignedBoxTest, MergeAndContainment)
{
	const Box first{{-2, 0, 1}, {1, 4, 5}};
	const Box second{{0, -3, 2}, {4, 2, 6}};
	const Box combined{{-2, -3, 1}, {4, 4, 6}};
	EXPECT_EQ(first.merged(second), combined);
	EXPECT_EQ(second.merged(first), combined);
	EXPECT_TRUE(combined.contains(first));
	EXPECT_TRUE(combined.contains(second));
	EXPECT_FALSE(first.contains(second));
}

TEST(AxisAlignedBoxTest, SurfaceAreaUsesDoubleIntermediates)
{
	const Box box{{0, 0, 0}, {2, 3, 4}};
	EXPECT_DOUBLE_EQ(box.surfaceArea(), 52.0);
	const float max = (std::numeric_limits<float>::max)();
	const Box extreme{{-max, -max, -max}, {max, max, max}};
	EXPECT_TRUE(extreme.isValid());
	EXPECT_TRUE(std::isfinite(extreme.surfaceArea()));
}
