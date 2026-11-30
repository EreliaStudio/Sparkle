#include <gtest/gtest.h>

#include "geometry/intersection.hpp"

namespace
{
	using namespace spk::Geometry;
	using RayIntersectionAlgorithm::intersect;
	using Status = RayIntersection::Status;
}

TEST(GeometryCapsuleTest, CylinderSideAndHemisphereEntries)
{
	const Capsule capsule{{{0, -1, 0}, {0, 1, 0}}, 0.5};
	const auto side = intersect(Ray({-3, 0, 0}, {1, 0, 0}, 6), capsule);
	ASSERT_EQ(side.status, Status::Hit);
	EXPECT_NEAR(side.distance, 2.5, 1e-12);
	EXPECT_EQ(side.normal, (Vector{-1, 0, 0}));
	const auto cap = intersect(Ray({0, 3, 0}, {0, -1, 0}, 6), capsule);
	ASSERT_EQ(cap.status, Status::Hit);
	EXPECT_NEAR(cap.distance, 1.5, 1e-12);
	EXPECT_EQ(cap.normal, (Vector{0, 1, 0}));
}

TEST(GeometryCapsuleTest, InitialOverlapBoundaryAndFiniteRay)
{
	const Capsule capsule{{{0, -1, 0}, {0, 1, 0}}, 0.5};
	EXPECT_EQ(intersect(Ray({}, {0, 1, 0}, 4), capsule).status, Status::InitialOverlap);
	EXPECT_EQ(intersect(Ray({0.5, 0, 0}, {1, 0, 0}, 0), capsule).status, Status::Hit);
	EXPECT_EQ(intersect(Ray({-3, 0, 0}, {1, 0, 0}, 2), capsule).status, Status::Miss);
	EXPECT_EQ(intersect(Ray({1, 3, 0}, {0, -1, 0}, 6), capsule).status, Status::Miss);
}

TEST(GeometryCapsuleTest, CollapsedSpineMatchesSphere)
{
	const Capsule capsule{{{0, 0, 0}, {0, 0, 0}}, 1};
	const Ray ray({-3, 0, 0}, {1, 0, 0}, 4);
	const auto capsuleHit = intersect(ray, capsule);
	const auto sphereHit = intersect(ray, Sphere{{}, 1});
	EXPECT_EQ(capsuleHit.status, sphereHit.status);
	EXPECT_EQ(capsuleHit.distance, sphereHit.distance);
	EXPECT_EQ(capsuleHit.normal, sphereHit.normal);
}
