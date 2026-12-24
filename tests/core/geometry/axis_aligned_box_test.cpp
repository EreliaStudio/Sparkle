#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "core/geometry/axis_aligned_box.hpp"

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

TEST(AxisAlignedBoxTest, CenterSizeAndVolumeOfTranslatedBox)
{
	const Box box{{-4, -2, 1}, {2, 6, 5}};
	EXPECT_EQ(box.center(), spk::Vector3(-1, 2, 3));
	EXPECT_EQ(box.size(), spk::Vector3(6, 8, 4));
	EXPECT_DOUBLE_EQ(box.volume(), 192.0);

	const Box translated{{6, 8, 11}, {12, 16, 15}};
	EXPECT_EQ(translated.center(), spk::Vector3(9, 12, 13));
	EXPECT_EQ(translated.size(), box.size());
	EXPECT_DOUBLE_EQ(translated.volume(), box.volume());
}

TEST(AxisAlignedBoxTest, PointLineAndPlaneHaveZeroVolume)
{
	const Box origin{};
	const Box point{{2, 3, 4}, {2, 3, 4}};
	const Box line{{2, 3, 4}, {8, 3, 4}};
	const Box plane{{2, 3, 4}, {8, 7, 4}};
	EXPECT_EQ(origin.center(), spk::Vector3());
	EXPECT_EQ(origin.size(), spk::Vector3());
	EXPECT_EQ(point.center(), point.minimum);
	EXPECT_EQ(point.size(), spk::Vector3());
	EXPECT_EQ(line.center(), spk::Vector3(5, 3, 4));
	EXPECT_EQ(line.size(), spk::Vector3(6, 0, 0));
	EXPECT_EQ(plane.center(), spk::Vector3(5, 5, 4));
	EXPECT_EQ(plane.size(), spk::Vector3(6, 4, 0));
	EXPECT_DOUBLE_EQ(origin.volume(), 0.0);
	EXPECT_DOUBLE_EQ(point.volume(), 0.0);
	EXPECT_DOUBLE_EQ(line.volume(), 0.0);
	EXPECT_DOUBLE_EQ(plane.volume(), 0.0);
}

TEST(AxisAlignedBoxTest, PointContainmentIncludesAllBoundaries)
{
	const Box box{{-2, -3, -4}, {2, 3, 4}};
	EXPECT_TRUE(box.contains(box.center()));
	EXPECT_TRUE(box.contains(spk::Vector3(2, 0, 0)));
	EXPECT_TRUE(box.contains(spk::Vector3(2, -3, 0)));
	for (const float x : {-2.0f, 2.0f})
	{
		for (const float y : {-3.0f, 3.0f})
		{
			for (const float z : {-4.0f, 4.0f})
			{
				EXPECT_TRUE(box.contains(spk::Vector3(x, y, z)));
			}
		}
	}
	EXPECT_FALSE(box.contains(spk::Vector3(-2.01f, 0, 0)));
	EXPECT_FALSE(box.contains(spk::Vector3(2.01f, 0, 0)));
	EXPECT_FALSE(box.contains(spk::Vector3(0, -3.01f, 0)));
	EXPECT_FALSE(box.contains(spk::Vector3(0, 3.01f, 0)));
	EXPECT_FALSE(box.contains(spk::Vector3(0, 0, -4.01f)));
	EXPECT_FALSE(box.contains(spk::Vector3(0, 0, 4.01f)));
}

TEST(AxisAlignedBoxTest, DegenerateBoundsContainOnlyPointsOnTheirGeometry)
{
	const Box point{{2, 3, 4}, {2, 3, 4}};
	const Box line{{2, 3, 4}, {8, 3, 4}};
	const Box plane{{2, 3, 4}, {8, 7, 4}};
	EXPECT_TRUE(point.contains(point.minimum));
	EXPECT_FALSE(point.contains(spk::Vector3(2, 3, 4.01f)));
	EXPECT_TRUE(line.contains(spk::Vector3(5, 3, 4)));
	EXPECT_FALSE(line.contains(spk::Vector3(5, 3.01f, 4)));
	EXPECT_TRUE(plane.contains(spk::Vector3(5, 5, 4)));
	EXPECT_FALSE(plane.contains(spk::Vector3(5, 5, 4.01f)));
}

TEST(AxisAlignedBoxTest, PointContainmentRejectsNonFiniteCoordinates)
{
	const Box box{{-1, -1, -1}, {1, 1, 1}};
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float infinity = std::numeric_limits<float>::infinity();
	for (const float invalid : {nan, infinity, -infinity})
	{
		EXPECT_FALSE(box.contains(spk::Vector3(invalid, 0, 0)));
		EXPECT_FALSE(box.contains(spk::Vector3(0, invalid, 0)));
		EXPECT_FALSE(box.contains(spk::Vector3(0, 0, invalid)));
	}
}

TEST(AxisAlignedBoxTest, CenterAndVolumeRemainFiniteAtExtremeCoordinates)
{
	const float max = (std::numeric_limits<float>::max)();
	const Box symmetric{{-max, -max, -max}, {max, max, max}};
	const Box positive{{max / 2.0f, max / 2.0f, max / 2.0f}, {max, max, max}};
	EXPECT_EQ(symmetric.center(), spk::Vector3());
	EXPECT_TRUE(symmetric.contains(symmetric.center()));
	EXPECT_TRUE(positive.contains(positive.center()));
	EXPECT_FLOAT_EQ(positive.center().x, max * 0.75f);
	const double extent = 2.0 * static_cast<double>(max);
	EXPECT_DOUBLE_EQ(symmetric.volume(), extent * extent * extent);
	EXPECT_TRUE(std::isfinite(symmetric.volume()));
	EXPECT_EQ(positive.size(), spk::Vector3(max / 2.0f, max / 2.0f, max / 2.0f));
}
