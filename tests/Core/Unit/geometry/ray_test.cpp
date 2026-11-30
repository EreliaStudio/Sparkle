#include <gtest/gtest.h>

#include <limits>

#include "geometry/intersection.hpp"

namespace
{
	using namespace spk::Geometry;
	using RayIntersectionAlgorithm::intersect;
	using Status = RayIntersection::Status;
}

TEST(GeometryRayTest, NormalizesDirectionAndRetainsFiniteWorldDistance)
{
	const Ray ray({1, 2, 3}, {10, 0, 0}, 4);
	EXPECT_EQ(ray.direction(), (Vector{1, 0, 0}));
	EXPECT_EQ(ray.pointAt(ray.distance()), (Vector{5, 2, 3}));
	const Segment point{{2, 3, 4}, {2, 3, 4}};
	EXPECT_EQ(point.ray().distance(), 0.0);
	EXPECT_EQ(point.ray().origin(), point.start);

	EXPECT_THROW((void)Ray({}, {}, 1), spk::Exception);
	EXPECT_THROW((void)Ray({}, {1, 0, 0}, -1), spk::Exception);
	EXPECT_THROW((void)Ray({}, {1, 0, 0}, std::numeric_limits<double>::infinity()), spk::Exception);
	EXPECT_THROW((void)Ray({std::numeric_limits<double>::quiet_NaN(), 0, 0}, {1, 0, 0}, 1), spk::Exception);
}

TEST(GeometryRayTest, SphereEntryAndFiniteEndpoint)
{
	const Sphere sphere{{0, 0, 0}, 1};
	const auto hit = intersect(Ray({-3, 0, 0}, {1, 0, 0}, 2), sphere);
	ASSERT_EQ(hit.status, Status::Hit);
	EXPECT_NEAR(hit.distance, 2.0, 1e-12);
	EXPECT_NEAR(hit.point.x, -1.0, 1e-12);
	EXPECT_EQ(hit.normal, (Vector{-1, 0, 0}));
	EXPECT_TRUE(hit.normalValid);
	EXPECT_EQ(intersect(Ray({-3, 0, 0}, {1, 0, 0}, 1.99), sphere).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({-3, 0, 0}, {-1, 0, 0}, 10), sphere).status, Status::Miss);
}

TEST(GeometryRayTest, SphereInteriorBoundaryAndTangent)
{
	const Sphere sphere{{0, 0, 0}, 1};
	const auto inside = intersect(Ray({}, {0, 1, 0}, 4), sphere);
	EXPECT_EQ(inside.status, Status::InitialOverlap);
	EXPECT_FALSE(inside.normalValid);
	const auto boundary = intersect(Ray({1, 0, 0}, {1, 0, 0}, 0), sphere);
	EXPECT_EQ(boundary.status, Status::Hit);
	EXPECT_EQ(boundary.distance, 0.0);
	const auto tangent = intersect(Ray({-2, 1, 0}, {1, 0, 0}, 4), sphere);
	ASSERT_EQ(tangent.status, Status::Hit);
	EXPECT_NEAR(tangent.distance, 2.0, 1e-10);
	EXPECT_EQ(intersect(Ray({-2, 2, 0}, {1, 0, 0}, 4), sphere).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({}, {1, 0, 0}, 1), Sphere{{}, -1}).status, Status::InvalidInput);
}

TEST(GeometryRayTest, BoxSlabsHandleParallelAxesAndClosedEndpoints)
{
	const AxisAlignedBox box{{-1, -1, -1}, {1, 1, 1}};
	const auto hit = intersect(Ray({-3, 1, 0}, {1, 0, 0}, 2), box);
	ASSERT_EQ(hit.status, Status::Hit);
	EXPECT_EQ(hit.distance, 2.0);
	EXPECT_EQ(hit.normal, (Vector{-1, 0, 0}));
	EXPECT_EQ(intersect(Ray({-3, 2, 0}, {1, 0, 0}, 5), box).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({-3, 0, 0}, {1, 0, 0}, 1.99), box).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({}, {1, 0, 0}, 0), box).status, Status::InitialOverlap);
	EXPECT_EQ(intersect(Ray({1, 1, 0}, {1, 0, 0}, 0), box).status, Status::Hit);
	EXPECT_EQ(intersect(Ray({}, {1, 0, 0}, 1), AxisAlignedBox{{1, 0, 0}, {0, 1, 1}}).status, Status::InvalidInput);
}

TEST(GeometryRayTest, LocalDifferencesPreserveLargeCoordinateHits)
{
	const double origin = 34359738368.0;
	const Sphere sphere{{origin, origin, origin}, 1};
	const auto hit = intersect(Ray({origin - 3, origin, origin}, {1, 0, 0}, 4), sphere);
	ASSERT_EQ(hit.status, Status::Hit);
	EXPECT_NEAR(hit.distance, 2.0, 1e-12);
	EXPECT_EQ(hit.point.x, origin - 1);
}
