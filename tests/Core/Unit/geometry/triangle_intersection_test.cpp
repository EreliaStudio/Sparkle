#include <gtest/gtest.h>

#include "geometry/intersection.hpp"

namespace
{
	using namespace spk::Geometry;
	using RayIntersectionAlgorithm::intersect;
	using Status = RayIntersection::Status;
}

TEST(GeometryTriangleTest, TwoSidedRayAndWinding)
{
	const Triangle triangle{{0, 0, 0}, {2, 0, 0}, {0, 2, 0}};
	const auto front = intersect(Ray({0.5, 0.5, 2}, {0, 0, -1}, 2), triangle);
	const auto back = intersect(Ray({0.5, 0.5, -2}, {0, 0, 1}, 2), triangle);
	ASSERT_EQ(front.status, Status::Hit);
	ASSERT_EQ(back.status, Status::Hit);
	EXPECT_EQ(front.distance, 2.0);
	EXPECT_EQ(front.normal, (Vector{0, 0, 1}));
	EXPECT_EQ(back.normal, (Vector{0, 0, -1}));
}

TEST(GeometryTriangleTest, BoundaryMissAndUnresolvedDegeneracy)
{
	const Triangle triangle{{0, 0, 0}, {2, 0, 0}, {0, 2, 0}};
	EXPECT_EQ(intersect(Ray({1, 1, 1}, {0, 0, -1}, 1), triangle).status, Status::Hit);
	EXPECT_EQ(intersect(Ray({2, 2, 1}, {0, 0, -1}, 2), triangle).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({0.5, 0.5, 1}, {0, 0, -1}, 0.5), triangle).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({0, 0, 0}, {1, 0, 0}, 2), triangle).status, Status::Hit);
	EXPECT_EQ(intersect(Ray({0, 0, 1}, {0, 0, -1}, 2), Triangle{{}, {}, {}}).status, Status::Indeterminate);
}

TEST(GeometryPlaneTest, ParallelAndSurfaceStart)
{
	const Plane plane{{0, 0, 0}, {0, 1, 0}};
	const auto hit = intersect(Ray({0, 2, 0}, {0, -1, 0}, 2), plane);
	ASSERT_EQ(hit.status, Status::Hit);
	EXPECT_EQ(hit.distance, 2.0);
	EXPECT_EQ(hit.normal, (Vector{0, 1, 0}));
	EXPECT_EQ(intersect(Ray({0, 2, 0}, {1, 0, 0}, 4), plane).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({}, {1, 0, 0}, 0), plane).status, Status::Hit);
	EXPECT_EQ(intersect(Ray({}, {1, 0, 0}, 0), Plane{{}, {0, 2, 0}}).status, Status::InvalidInput);
}

TEST(GeometryTriangleTest, CoplanarRayEntersThroughTriangleEdge)
{
	const Triangle triangle{{0, 0, 0}, {2, 0, 0}, {0, 2, 0}};
	const auto hit = intersect(Ray({-1, 0.5, 0}, {1, 0, 0}, 4), triangle);
	ASSERT_EQ(hit.status, Status::Hit);
	EXPECT_NEAR(hit.distance, 1.0, 1e-12);
	EXPECT_EQ(intersect(Ray({-1, 3, 0}, {1, 0, 0}, 4), triangle).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({-1, 0.5, 0}, {1, 0, 0}, 0.5), triangle).status, Status::Miss);
}
