#include <gtest/gtest.h>

#include "geometry/shape_cast.hpp"

using namespace spk::Geometry;

TEST(ShapeCastTest, SphereHitsThinWallBeforeEnd)
{
	const MovingShape sphere = Sphere{{-100, 0, 0}, 0.5};
	const CastTarget wall = OrientedBox{{0, 0, 0}, {0.005, 3, 3}};
	const auto hit = ShapeCastAlgorithm::cast(sphere, {200, 0, 0}, wall);
	EXPECT_EQ(hit.status, ShapeCast::Status::Hit);
	EXPECT_NEAR(hit.safeFraction, 99.495 / 200.0, 1e-7);
	EXPECT_LE(hit.safeFraction, 99.495 / 200.0);
	EXPECT_NEAR(hit.contact.normal.x, -1.0, 1e-8);
}

TEST(ShapeCastTest, CapsuleAgainstTriangle)
{
	const MovingShape capsule = Capsule{{{-3, 0, 0}, {-3, 1, 0}}, 0.25};
	const CastTarget triangle = Triangle{{0, -3, -3}, {0, 5, -3}, {0, 0, 5}};
	const auto hit = ShapeCastAlgorithm::cast(capsule, {6, 0, 0}, triangle);
	EXPECT_EQ(hit.status, ShapeCast::Status::Hit);
	EXPECT_NEAR(hit.safeFraction, 2.75 / 6.0, 1e-7);
}

TEST(ShapeCastTest, InitialPenetrationAndTouchingSeparation)
{
	const CastTarget target = Sphere{{0, 0, 0}, 1};
	EXPECT_EQ(ShapeCastAlgorithm::cast(Sphere{{1, 0, 0}, 1}, {5, 0, 0}, target).status, ShapeCast::Status::InitialOverlap);
	EXPECT_EQ(ShapeCastAlgorithm::cast(Sphere{{2, 0, 0}, 1}, {5, 0, 0}, target).status, ShapeCast::Status::Miss);
	EXPECT_EQ(ShapeCastAlgorithm::cast(Sphere{{2, 0, 0}, 1}, {0, 5, 0}, target).status, ShapeCast::Status::Miss);
	const auto hit = ShapeCastAlgorithm::cast(Sphere{{2, 0, 0}, 1}, {-5, 0, 0}, target);
	EXPECT_EQ(hit.status, ShapeCast::Status::Hit);
	EXPECT_EQ(hit.safeFraction, 0.0);
}

TEST(ShapeCastTest, InvalidAndDegenerateTargetsDoNotAuthorizeMotion)
{
	EXPECT_EQ(ShapeCastAlgorithm::cast(Sphere{{0, 0, 0}, -1}, {1, 0, 0}, Sphere{{5, 0, 0}, 1}).status, ShapeCast::Status::InvalidInput);
	const auto result = ShapeCastAlgorithm::cast(Sphere{{0, 0, 0}, 1}, {5, 0, 0}, Triangle{{3, 0, 0}, {3, 0, 0}, {3, 0, 0}});
	EXPECT_EQ(result.status, ShapeCast::Status::Indeterminate);
	EXPECT_EQ(result.safeFraction, 0.0);
}

TEST(ShapeCastTest, SphereSphereImpactMatchesAnalyticTime)
{
	for (int offset = 1; offset <= 50; ++offset)
	{
		const auto result = ShapeCastAlgorithm::cast(Sphere{{-static_cast<double>(offset) - 2, 0, 0}, 1}, {100, 0, 0}, Sphere{{0, 0, 0}, 1});
		EXPECT_EQ(result.status, ShapeCast::Status::Hit);
		EXPECT_NEAR(result.safeFraction, offset / 100.0, 1e-7);
		EXPECT_LE(result.safeFraction, offset / 100.0);
	}
}
