#include <gtest/gtest.h>

#include "geometry/contact.hpp"

namespace
{
	using namespace spk::Geometry;
	using ContactAlgorithm::overlap;
	using Status = Contact::Status;
	const Triangle surface{{0, 0, 0}, {4, 0, 0}, {0, 4, 0}};
}

TEST(GeometryTriangleContactTest, SphereFaceEdgeAndVertex)
{
	const auto face = overlap(Sphere{{1, 1, 0.25}, 0.5}, surface);
	ASSERT_EQ(face.status, Status::Penetrating);
	EXPECT_NEAR(face.penetration, 0.25, 1e-12);
	EXPECT_EQ(face.normal, (Vector{0, 0, 1}));
	EXPECT_EQ(face.secondPoint, (Vector{1, 1, 0}));
	EXPECT_EQ(overlap(Sphere{{1, -0.5, 0}, 0.5}, surface).status, Status::Touching);
	EXPECT_EQ(overlap(Sphere{{-0.25, -0.25, 0}, 0.5}, surface).status, Status::Penetrating);
	EXPECT_EQ(overlap(Sphere{{3, 3, 0}, 0.5}, surface).status, Status::Separated);
	EXPECT_EQ(overlap(surface, Sphere{{1, 1, 0.25}, 0.5}).normal, -face.normal);
}

TEST(GeometryTriangleContactTest, CapsuleSpineAndFaceCrossings)
{
	const Capsule above{{{-1, 1, 0.25}, {5, 1, 0.25}}, 0.5};
	const auto contact = overlap(above, surface);
	ASSERT_EQ(contact.status, Status::Penetrating);
	EXPECT_NEAR(contact.penetration, 0.25, 1e-12);
	const Capsule crossing{{{1, 1, -2}, {1, 1, 2}}, 0.2};
	EXPECT_EQ(overlap(crossing, surface).status, Status::Penetrating);
	EXPECT_FALSE(overlap(crossing, surface).normalValid);
	EXPECT_EQ(overlap(Capsule{{{-1, 1, 1}, {5, 1, 1}}, 0.5}, surface).status, Status::Separated);
}

TEST(GeometryTriangleContactTest, BoxTriangleSeparatingAxisAndDegeneracy)
{
	const OrientedBox box{{1, 1, 0.25}, {0.5, 0.5, 0.5}};
	const auto contact = overlap(box, surface);
	EXPECT_EQ(contact.status, Status::Penetrating);
	EXPECT_NEAR(contact.penetration, 0.25, 1e-12);
	EXPECT_EQ(contact.normal, (Vector{0, 0, 1}));
	EXPECT_EQ(overlap(OrientedBox{{1, 1, 0.5}, {0.5, 0.5, 0.5}}, surface).status, Status::Touching);
	EXPECT_EQ(overlap(OrientedBox{{1, 1, 2}, {0.5, 0.5, 0.5}}, surface).status, Status::Separated);
	EXPECT_EQ(overlap(box, Triangle{{}, {}, {}}).status, Status::Indeterminate);
}
