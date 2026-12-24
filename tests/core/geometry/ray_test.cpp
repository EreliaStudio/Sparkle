#include <gtest/gtest.h>

#include <limits>

#include "core/geometry/ray.hpp"

namespace
{
	using Box = spk::Geometry::AxisAlignedBox;
	using Ray = spk::Geometry::Ray;
	const Box unit{{0, 0, 0}, {1, 1, 1}};
}

TEST(RayTest, ReportsWorldDistancesAndClipsToFiniteRange)
{
	const Ray ray({-2, 0.5f, 0.5f}, {8, 0, 0});
	const auto full = ray.intersect(unit, 10);
	ASSERT_TRUE(full.has_value());
	EXPECT_DOUBLE_EQ(full->entry, 2);
	EXPECT_DOUBLE_EQ(full->exit, 3);
	EXPECT_FALSE(ray.intersect(unit, 1.99).has_value());
	const auto clipped = ray.intersect(unit, 2.5);
	ASSERT_TRUE(clipped.has_value());
	EXPECT_DOUBLE_EQ(clipped->exit, 2.5);
}

TEST(RayTest, RejectsParallelMissesAndBoundsBehindOrigin)
{
	EXPECT_FALSE(Ray({-2, 2, 0.5f}, {1, 0, 0}).intersect(unit, 10).has_value());
	EXPECT_FALSE(Ray({-2, 0.5f, 0.5f}, {-1, 0, 0}).intersect(unit, 10).has_value());
}

TEST(RayTest, IncludesEdgesCornersAndDistanceEndpoints)
{
	const auto edge = Ray({-1, 0, 0}, {1, 0, 0}).intersect(unit, 1);
	ASSERT_TRUE(edge.has_value());
	EXPECT_DOUBLE_EQ(edge->entry, 1);
	EXPECT_DOUBLE_EQ(edge->exit, 1);
	const auto point = Ray({0, 0, -1}, {0, 0, 1}).intersect(Box{}, 2);
	ASSERT_TRUE(point.has_value());
	EXPECT_DOUBLE_EQ(point->entry, point->exit);
}

TEST(RayTest, HandlesInsideOriginAndNegativeDirection)
{
	const auto inside = Ray({0.5f, 0.5f, 0.5f}, {-1, 0, 0}).intersect(unit, 2);
	ASSERT_TRUE(inside.has_value());
	EXPECT_DOUBLE_EQ(inside->entry, 0);
	EXPECT_DOUBLE_EQ(inside->exit, 0.5);
	const auto reverse = Ray({2, 0.5f, 0.5f}, {-1, 0, 0}).intersect(unit, 3);
	ASSERT_TRUE(reverse.has_value());
	EXPECT_DOUBLE_EQ(reverse->entry, 1);
	EXPECT_DOUBLE_EQ(reverse->exit, 2);
}

TEST(RayTest, RejectsInvalidInputAndNormalizesExtremeDirections)
{
	const float infinity = std::numeric_limits<float>::infinity();
	const float nan = std::numeric_limits<float>::quiet_NaN();
	EXPECT_THROW((Ray({}, {})), std::invalid_argument);
	EXPECT_THROW((Ray({infinity, 0, 0}, {1, 0, 0})), std::invalid_argument);
	EXPECT_THROW((Ray({}, {nan, 0, 0})), std::invalid_argument);
	const Ray ray({}, {1, 0, 0});
	EXPECT_THROW((void)ray.intersect(unit, -1), std::invalid_argument);
	EXPECT_THROW((void)ray.intersect(unit, infinity), std::invalid_argument);
	EXPECT_THROW((void)ray.intersect((Box{{1, 0, 0}, {0, 1, 1}}), 10), std::invalid_argument);
	const float large = (std::numeric_limits<float>::max)();
	const Ray diagonal({}, {large, large, 0});
	EXPECT_NEAR(diagonal.direction().length(), 1.0, 1e-14);
}

TEST(RayTest, ExplicitLengthLimitsIntersection)
{
	const Ray ray({-2, 0.5f, 0.5f}, {1, 0, 0}, 1.5);
	EXPECT_DOUBLE_EQ(ray.length(), 1.5);
	EXPECT_FALSE(ray.intersect(unit, 10).has_value());
	EXPECT_THROW((Ray({}, {1, 0, 0}, -1)), std::invalid_argument);
}
