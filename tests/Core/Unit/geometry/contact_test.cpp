#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <random>

#include "geometry/contact.hpp"

namespace
{
	using namespace spk::Geometry;
	using ContactAlgorithm::overlap;
	using Status = Contact::Status;
}

TEST(GeometryContactTest, SpherePairDistinguishesSeparatedTouchingAndPenetrating)
{
	const Sphere target{{0, 0, 0}, 1};
	EXPECT_EQ(overlap(Sphere{{3, 0, 0}, 1}, target).status, Status::Separated);
	const auto touching = overlap(Sphere{{2, 0, 0}, 1}, target);
	EXPECT_EQ(touching.status, Status::Touching);
	const auto contact = overlap(Sphere{{1.5, 0, 0}, 1}, target);
	ASSERT_EQ(contact.status, Status::Penetrating);
	EXPECT_TRUE(contact.penetrationValid);
	EXPECT_NEAR(contact.penetration, 0.5, 1e-12);
	EXPECT_EQ(contact.normal, (Vector{1, 0, 0}));
	EXPECT_EQ(contact.firstPoint, (Vector{0.5, 0, 0}));
	EXPECT_EQ(contact.secondPoint, (Vector{1, 0, 0}));
	const auto reversed = overlap(target, Sphere{{1.5, 0, 0}, 1});
	EXPECT_EQ(reversed.normal, -contact.normal);
	EXPECT_EQ(reversed.firstPoint, contact.secondPoint);
	EXPECT_EQ(overlap(target, target).status, Status::Penetrating);
	EXPECT_FALSE(overlap(target, target).normalValid);
	EXPECT_EQ(overlap(Sphere{{}, -1}, target).status, Status::InvalidInput);
}

TEST(GeometryContactTest, CapsulePairsConsiderInteriorSpineFeatures)
{
	const Capsule vertical{{{0, -2, 0}, {0, 2, 0}}, 0.5};
	const Capsule horizontal{{{-2, 0, 0.75}, {2, 0, 0.75}}, 0.5};
	const auto contact = overlap(vertical, horizontal);
	ASSERT_EQ(contact.status, Status::Penetrating);
	EXPECT_NEAR(contact.penetration, 0.25, 1e-12);
	EXPECT_EQ(contact.normal, (Vector{0, 0, -1}));
	const auto reversed = overlap(horizontal, vertical);
	EXPECT_EQ(reversed.normal, -contact.normal);
	EXPECT_NEAR(reversed.penetration, contact.penetration, 1e-12);
	EXPECT_EQ(overlap(vertical, Capsule{{{-2, 0, 0}, {2, 0, 0}}, 0.5}).status, Status::Penetrating);
	EXPECT_EQ(overlap(Sphere{{1, 0, 0}, 0.5}, vertical).status, Status::Touching);
}

TEST(GeometryContactTest, SphereBoxContainmentUsesNearestFace)
{
	const OrientedBox box{{}, {2, 1, 3}};
	const auto inside = overlap(Sphere{{0, 0.5, 0}, 0.25}, box);
	ASSERT_EQ(inside.status, Status::Penetrating);
	EXPECT_NEAR(inside.penetration, 0.75, 1e-12);
	EXPECT_EQ(inside.normal, (Vector{0, 1, 0}));
	const auto outside = overlap(Sphere{{2.5, 0, 0}, 0.5}, box);
	EXPECT_EQ(outside.status, Status::Touching);
	EXPECT_EQ(overlap(box, Sphere{{2.5, 0, 0}, 0.5}).normal, -outside.normal);
}

TEST(GeometryContactTest, CapsuleBoxTestsEntireSegmentNotOnlyEndpoints)
{
	const OrientedBox box{{}, {1, 1, 1}};
	const Capsule above{{{-5, 1.25, 0}, {5, 1.25, 0}}, 0.5};
	const auto contact = overlap(above, box);
	ASSERT_EQ(contact.status, Status::Penetrating);
	EXPECT_NEAR(contact.penetration, 0.25, 1e-12);
	EXPECT_EQ(contact.normal, (Vector{0, 1, 0}));
	const auto deep = overlap(Capsule{{{-5, 0, 0}, {5, 0, 0}}, 0.5}, box);
	EXPECT_EQ(deep.status, Status::Penetrating);
	EXPECT_FALSE(deep.normalValid);
	EXPECT_EQ(overlap(Capsule{{{-5, 2, 0}, {5, 2, 0}}, 0.5}, box).status, Status::Separated);
}

TEST(GeometryContactTest, OrientedBoxesUseSeparatingAxes)
{
	const OrientedBox box{{}, {1, 1, 1}};
	const double diagonal = std::sqrt(0.5);
	const OrientedBox rotated{{2.2, 0, 0}, {1, 1, 1}, {Vector{diagonal, diagonal, 0}, Vector{-diagonal, diagonal, 0}, Vector{0, 0, 1}}};
	EXPECT_EQ(overlap(box, rotated).status, Status::Penetrating);
	EXPECT_EQ(overlap(OrientedBox{{4, 0, 0}, {1, 1, 1}}, rotated).status, Status::Penetrating);
	EXPECT_EQ(overlap(box, OrientedBox{{3, 0, 0}, {1, 1, 1}}).status, Status::Separated);
	EXPECT_EQ(overlap(box, OrientedBox{{2, 0, 0}, {1, 1, 1}}).status, Status::Touching);
}

TEST(GeometryContactTest, SeededSpherePairsMatchSquaredDistanceOracle)
{
	std::mt19937 random(53172);
	std::uniform_real_distribution<double> coordinate(-10.0, 10.0);
	std::uniform_real_distribution<double> radius(0.1, 4.0);
	for (int i = 0; i < 2000; ++i)
	{
		const Sphere a{{coordinate(random), coordinate(random), coordinate(random)}, radius(random)};
		const Sphere b{{coordinate(random), coordinate(random), coordinate(random)}, radius(random)};
		const auto delta = a.center - b.center;
		const double sum = a.radius + b.radius;
		const bool expected = delta.dot(delta) <= sum * sum;
		const auto ab = overlap(a, b);
		const auto ba = overlap(b, a);
		EXPECT_EQ(ab.overlaps(), expected);
		EXPECT_EQ(ab.status, ba.status);
		if (ab.normalValid && ba.normalValid)
		{
			EXPECT_NEAR(ab.normal.dot(ba.normal), -1.0, 1e-12);
		}
	}
}
