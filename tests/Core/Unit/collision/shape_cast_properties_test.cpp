#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <random>

#include "../../../../src/collision/shape_cast_algorithm.hpp"
#include "../../../Common/collision/shape_cast_oracles.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;
	using namespace sparkle_test::collision;

	TEST(ShapeCastPropertyTest, AllOrderedPrimitiveDistancesMatchRoundedCore)
	{
		const auto identity = Matrix4x4::identity();
		std::mt19937 random(0x5ca57u);
		for (const auto &a : Cores)
		{
			for (const auto &b : Cores)
			{
				for (int i = 0; i < 256; ++i)
				{
					const auto coordinate = [&] {
						return static_cast<float>(static_cast<int>(random() % 129) - 64) / 16;
					};
					const Vector3 offset{coordinate(), coordinate(), coordinate()};
					const double expected = signedDistance(a, b, Point(offset));
					if (expected < 0.05)
					{
						continue;
					}
					SCOPED_TRACE(::testing::Message() << "pair=" << a.shape.index() << ',' << b.shape.index() << " sample=" << i << " offset=" << offset);
					const auto shifted = Matrix4x4::translation(offset);
					const auto actual = distance(a.shape, identity, b.shape, shifted);
					ASSERT_TRUE(actual);
					EXPECT_TRUE(actual->converged);
					EXPECT_LE(actual->lower, expected + 1e-8);
					EXPECT_GE(actual->upper, expected - 1e-8);
					EXPECT_NEAR(actual->upper, expected, 1e-6);
					EXPECT_NEAR((actual->witness.moving - actual->witness.obstacle).length(), expected, 1e-6);
					EXPECT_NEAR(actual->separatingNormal.length(), 1, 1e-8);
				}
			}
		}
	}

	TEST(ShapeCastPropertyTest, EveryPrimitivePairPenetrationAndSeparation)
	{
		const auto identity = Matrix4x4::identity();
		for (std::size_t i = 0; i < Cores.size(); ++i)
		{
			for (std::size_t j = 0; j < Cores.size(); ++j)
			{
				const auto &a = Cores[i], &b = Cores[j];
				SCOPED_TRACE(i * Cores.size() + j);
				const float offset = static_cast<float>(a.half.x + b.half.x + a.radius + b.radius - 0.125);
				const auto shifted = Matrix4x4::translation(offset, 0, 0);
				const auto hit = cast(a.shape, identity, b.shape, shifted, {});
				ASSERT_EQ(hit.status, Status::InitialOverlap);
				ASSERT_TRUE(hit.normal && hit.penetrationDepth && hit.witness);
				EXPECT_NEAR(*hit.penetrationDepth, 0.125, 1e-5);
				EXPECT_NEAR(hit.normal->x, -1, 1e-5);
				const Point depth{*hit.penetrationDepth, *hit.penetrationDepth, *hit.penetrationDepth};
				EXPECT_NEAR((hit.witness->moving - hit.witness->obstacle + *hit.normal * depth).length(), 0, 1e-5);
				const auto separated = Matrix4x4::translation(Vector3(*hit.normal * Point{depth.x + 0.001, depth.y + 0.001, depth.z + 0.001}));
				EXPECT_EQ(cast(a.shape, separated, b.shape, shifted, {}).status, Status::Miss);
			}
		}
	}

	TEST(ShapeCastPropertyTest, SeededPrimitiveSweepsMatchCrossSection)
	{
		const auto identity = Matrix4x4::identity();
		std::mt19937 random(0x9b345u);
		for (const auto &a : Cores)
		{
			for (const auto &b : Cores)
			{
				const auto half = a.half + b.half;
				const double radius = a.radius + b.radius;
				for (int i = 0; i < 128; ++i)
				{
					const float y = static_cast<float>(static_cast<int>(random() % 65) - 32) / 16;
					const float z = static_cast<float>(static_cast<int>(random() % 65) - 32) / 16;
					const double dy = (std::max)(0.0, std::abs(static_cast<double>(y)) - half.y);
					const double dz = (std::max)(0.0, std::abs(static_cast<double>(z)) - half.z);
					const double remaining = radius * radius - dy * dy - dz * dz;
					SCOPED_TRACE(::testing::Message() << "pair=" << a.shape.index() << ',' << b.shape.index() << " sample=" << i << " y=" << y << " z=" << z);
					const auto start = Matrix4x4::translation(-5, y, z);
					const auto hit = cast(a.shape, start, b.shape, identity, {10, 0, 0});
					if (remaining < 0)
					{
						EXPECT_EQ(hit.status, Status::Miss);
					}
					else
					{
						ASSERT_EQ(hit.status, Status::Impact);
						EXPECT_NEAR(hit.distance, 5 - half.x - std::sqrt(remaining), 2e-4);
						ASSERT_TRUE(hit.witness);
						EXPECT_LT((hit.witness->moving - hit.witness->obstacle).length(), 1e-6);
						const auto before = Matrix4x4::translation(static_cast<float>(-5 + hit.distance - 0.01), y, z);
						EXPECT_EQ(cast(a.shape, before, b.shape, identity, {}).status, Status::Miss);
					}
				}
			}
		}
	}

	TEST(ShapeCastPropertyTest, RotatedBoxesMatchIndependentProjectionIntervals)
	{
		const CollisionGeometry::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
		std::mt19937 random(0x2d5a7u);
		for (int i = 0; i < 512; ++i)
		{
			SCOPED_TRACE(i);
			const float angleA = static_cast<float>(random() % 360), angleB = static_cast<float>(random() % 360);
			const float y = static_cast<float>(static_cast<int>(random() % 129) - 64) / 16;
			const auto ma = Matrix4x4::translation(-5, y, 0) * Matrix4x4::rotation(0, 0, angleA);
			const auto mb = Matrix4x4::rotation(0, 0, angleB);
			const Point motion{10, 0, 0};
			const auto expected = planarBoxSweep(a, ma, b, mb, motion);
			const auto actual = cast(a, ma, b, mb, motion);
			if (!expected)
			{
				EXPECT_EQ(actual.status, Status::Miss);
			}
			else
			{
				ASSERT_EQ(actual.status, Status::Impact);
				EXPECT_NEAR(actual.time, *expected, 1e-6);
			}
		}
	}

	TEST(ShapeCastPropertyTest, RigidFrameAndUniformScalePreserveTime)
	{
		const CollisionGeometry::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
		const auto ma = Matrix4x4::translation(-5, 0.25f, 0) * Matrix4x4::rotation(0, 0, 23);
		const auto mb = Matrix4x4::rotation(0, 0, -37);
		const auto reference = cast(a, ma, b, mb, {10, 0, 0});
		ASSERT_EQ(reference.status, Status::Impact);
		for (const float scale : {0.01f, 1.0f, 100.0f})
		{
			for (const float angle : {0.0f, 19.0f, 90.0f, 177.0f})
			{
				const auto linear = Matrix4x4::rotation(0, 0, angle) * Matrix4x4::scale(scale, scale, scale);
				const auto frame = Matrix4x4::translation(5, -3, 2) * linear;
				const auto velocity = linear * Vector4{10, 0, 0, 0};
				const auto actual = cast(a, frame * ma, b, frame * mb, {velocity.x, velocity.y, velocity.z});
				ASSERT_EQ(actual.status, Status::Impact);
				EXPECT_NEAR(actual.time, reference.time, 2e-5);
			}
		}
	}

	TEST(ShapeCastPropertyTest, ReverseAndRepeatAreConsistent)
	{
		const CollisionGeometry::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
		const auto ma = Matrix4x4::translation(-5, 0.25f, 0) * Matrix4x4::rotation(0, 0, 23);
		const auto mb = Matrix4x4::rotation(0, 0, -37);
		const Point motion{10, 0, 0};
		const auto first = cast(a, ma, b, mb, motion);
		ASSERT_EQ(first.status, Status::Impact);
		const auto reverse = cast(b, mb, a, ma, -motion);
		ASSERT_EQ(reverse.status, Status::Impact);
		EXPECT_NEAR(reverse.time, first.time, 1e-6);
		for (int i = 0; i < 100; ++i)
		{
			const auto repeated = cast(a, ma, b, mb, motion);
			ASSERT_EQ(repeated.status, first.status);
			EXPECT_DOUBLE_EQ(repeated.time, first.time);
			EXPECT_EQ(repeated.translation, first.translation);
			EXPECT_EQ(repeated.normal, first.normal);
		}
	}

	TEST(ShapeCastPropertyTest, LargeCoordinatesAndDisplacement)
	{
		const CollisionGeometry::Sphere sphere{};
		const auto start = Matrix4x4::translation(1000000, -1000000, 1000000);
		const auto target = Matrix4x4::translation(1000005, -1000000, 1000000);
		const auto hit = cast(sphere, start, sphere, target, {1000000, 0, 0});
		ASSERT_EQ(hit.status, Status::Impact);
		EXPECT_NEAR(hit.distance, 4, 1e-9);
		EXPECT_NEAR(hit.time, 4e-6, 1e-12);
		EXPECT_EQ(cast(sphere, start, sphere, target, {1e-12, 0, 0}).status, Status::Miss);
	}

	TEST(ShapeCastPropertyTest, CoincidentAndContainedShapes)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Sphere a{{}, 1}, b{{}, 0.5f};
		const auto spheres = cast(a, identity, b, identity, {});
		ASSERT_EQ(spheres.status, Status::InitialOverlap);
		ASSERT_TRUE(spheres.penetrationDepth);
		EXPECT_DOUBLE_EQ(*spheres.penetrationDepth, 1.5);
		const CollisionGeometry::Box outer{{}, {4, 6, 8}}, inner{{}, {1, 1, 1}};
		const auto boxes = cast(inner, identity, outer, identity, {});
		ASSERT_EQ(boxes.status, Status::InitialOverlap);
		ASSERT_TRUE(boxes.penetrationDepth);
		EXPECT_NEAR(*boxes.penetrationDepth, 2.5, 1e-6);
	}

	TEST(ShapeCastPropertyTest, NearlySingularAffineTransforms)
	{
		const CollisionGeometry::Box box{};
		const auto identity = Matrix4x4::identity();
		for (const float thickness : {0.0f, 0.00001f, 0.01f})
		{
			const auto thin = Matrix4x4::translation(5, 0, 0) * Matrix4x4::scale(thickness, 1, 1);
			const auto hit = cast(box, identity, box, thin, {10, 0, 0});
			ASSERT_EQ(hit.status, Status::Impact);
			EXPECT_NEAR(hit.distance, 4.5 - thickness * 0.5, 1e-6);
		}
	}

	TEST(ShapeCastPropertyTest, CapsuleBarrelAndEndCapHaveDifferentImpactTimes)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Capsule capsule{{}, 0.5f, 1};
		const CollisionGeometry::Sphere sphere{{}, 0.25f};
		for (const float height : {0.0f, 1.0f, 1.5f, 1.75f, 2.0f})
		{
			const auto hit = cast(sphere, Matrix4x4::translation(-5, height, 0), capsule, identity, {10, 0, 0});
			if (height > 1.75f)
			{
				EXPECT_EQ(hit.status, Status::Miss);
			}
			else
			{
				ASSERT_EQ(hit.status, Status::Impact);
				const double cap = (std::max)(0.0, static_cast<double>(height) - 1);
				EXPECT_NEAR(hit.distance, 5 - std::sqrt(0.5625 - cap * cap), 2e-4);
			}
		}
	}

	TEST(ShapeCastPropertyTest, AffineGJKDistanceAgainstParallelFace)
	{
		auto affine = Matrix4x4::identity();
		affine[0][0] = 2;
		affine[1][1] = 0.5f;
		affine[1][0] = 0.25f;
		const CollisionGeometry::Box box{{}, {2, 2, 2}};
		const auto target = Matrix4x4::translation(0, 0, 5);
		const auto result = distance(box, affine, box, target);
		ASSERT_TRUE(result);
		EXPECT_TRUE(result->converged);
		EXPECT_NEAR(result->lower, 3, 1e-8);
		EXPECT_NEAR(result->upper, 3, 1e-8);
		EXPECT_NEAR(result->separatingNormal.z, -1, 1e-8);
	}

	TEST(ShapeCastPropertyTest, AlmostParallelBoxesPreserveImpactTime)
	{
		const CollisionGeometry::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
		const auto ma = Matrix4x4::translation(-5, 0.25f, 0);
		for (const float angle : {0.0001f, 0.001f, 0.01f, 0.1f})
		{
			const auto mb = Matrix4x4::rotation(0, 0, angle);
			const Point motion{10, 0, 0};
			const auto expected = planarBoxSweep(a, ma, b, mb, motion);
			ASSERT_TRUE(expected);
			const auto actual = cast(a, ma, b, mb, motion);
			ASSERT_EQ(actual.status, Status::Impact);
			EXPECT_NEAR(actual.time, *expected, 1e-6);
		}
	}

	TEST(ShapeCastPropertyTest, PrimitiveWitnessesBelongToTheirSurfaces)
	{
		const auto identity = Matrix4x4::identity();
		const RoundedCore point{CollisionGeometry::Sphere{{}, 0}, {}, 0};
		for (const auto &a : Cores)
		{
			for (const auto &b : Cores)
			{
				const Point offset{5, 0.25, 0.125};
				const auto transform = Matrix4x4::translation(Vector3(offset));
				const auto result = distance(a.shape, identity, b.shape, transform);
				ASSERT_TRUE(result && result->converged);
				EXPECT_NEAR(signedDistance(a, point, result->witness.moving), 0, 1e-7);
				EXPECT_NEAR(signedDistance(b, point, result->witness.obstacle - offset), 0, 1e-7);
			}
		}
	}

	// Fault-injection test of the internal support-map failure boundary.
	// Public inputs remain validated and cannot supply this invalid map.
	TEST(ShapeCastPropertyTest, InvalidSupportDoesNotBecomeAFalseMiss)
	{
		const auto invalid = [](const Point &) {
			return Point{std::numeric_limits<double>::quiet_NaN(), 0, 0};
		};
		const auto origin = [](const Point &) {
			return Point{};
		};
		const auto query = convexDistance(invalid, origin, {});
		EXPECT_FALSE(query.converged);
		EXPECT_EQ(convexCast(invalid, origin, {1, 0, 0}).status, Status::NonConvergent);
	}

	TEST(ShapeCastPropertyTest, SeededObliqueSweepsMatchSAT)
	{
		const CollisionGeometry::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
		std::mt19937 random(0x5a77u);
		for (int i = 0; i < 512; ++i)
		{
			SCOPED_TRACE(i);
			const auto coordinate = [&] {
				return static_cast<float>(static_cast<int>(random() % 129) - 64) / 16;
			};
			const auto ma = Matrix4x4::translation(-5, coordinate(), coordinate()) * Matrix4x4::rotation(0, 0, static_cast<float>(random() % 360));
			const auto mb = Matrix4x4::rotation(0, 0, static_cast<float>(random() % 360));
			const Point motion{10, coordinate(), coordinate()};
			const auto expected = planarBoxSweep(a, ma, b, mb, motion);
			const auto actual = cast(a, ma, b, mb, motion);
			if (expected)
			{
				ASSERT_EQ(actual.status, Status::Impact);
				EXPECT_NEAR(actual.time, *expected, 1e-6);
			}
			else
			{
				EXPECT_EQ(actual.status, Status::Miss);
			}
		}
	}

	TEST(ShapeCastPropertyTest, GeneralAffineBoxesMatchFifteenAxisOracle)
	{
		const CollisionGeometry::Box a{{0.125f, 0, 0}, {1, 2, 1}}, b{{}, {2, 1, 1}};
		std::mt19937 random(0x15a715u);
		auto shear = Matrix4x4::identity();
		shear[1][0] = 0.25f;
		shear[2][1] = -0.125f;
		const auto angle = [&] {
			return static_cast<float>(random() % 360);
		};
		const auto coordinate = [&] {
			return static_cast<float>(static_cast<int>(random() % 65) - 32) / 16;
		};
		for (int i = 0; i < 512; ++i)
		{
			SCOPED_TRACE(i);
			const auto ma = Matrix4x4::translation(-5, coordinate(), coordinate()) * Matrix4x4::rotation(angle(), angle(), angle()) * shear;
			const auto mb = Matrix4x4::rotation(angle(), angle(), angle()) * Matrix4x4::scale(-1.5f, 0.5f, 2);
			const Point motion{10, coordinate(), coordinate()};
			const auto expected = affineBoxSweep(a, ma, b, mb, motion);
			const auto actual = cast(a, ma, b, mb, motion);
			if (expected)
			{
				ASSERT_EQ(actual.status, Status::Impact);
				EXPECT_NEAR(actual.time, *expected, 1e-6);
			}
			else
			{
				EXPECT_EQ(actual.status, Status::Miss);
			}
		}
	}

	TEST(ShapeCastPropertyTest, RotatedPrimitiveDistanceUsesGeneralSupport)
	{
		const auto frame = Matrix4x4::rotation(19, 23, 37);
		for (const auto &a : Cores)
		{
			for (const auto &b : Cores)
			{
				SCOPED_TRACE(::testing::Message() << "pair=" << a.shape.index() << ',' << b.shape.index());
				const Point offset{5, 0.25, 0.125};
				const auto shifted = frame * Matrix4x4::translation(Vector3(offset));
				const auto actual = distance(a.shape, frame, b.shape, shifted);
				ASSERT_TRUE(actual);
				const double expected = signedDistance(a, b, offset);
				EXPECT_LE(actual->lower, expected + 1e-6);
				EXPECT_GE(actual->upper, expected - 1e-6);
				EXPECT_NEAR(actual->upper, expected, 1e-6);
				EXPECT_NEAR(actual->lower, expected, 1e-6);
				EXPECT_NEAR((actual->witness.moving - actual->witness.obstacle).length(), expected, 1e-6);
			}
		}
	}

	TEST(ShapeCastPropertyTest, RotatedPrimitivePenetrationUsesGeneralEPA)
	{
		const auto frame = Matrix4x4::rotation(19, 23, 37);
		for (const auto &a : Cores)
		{
			for (const auto &b : Cores)
			{
				SCOPED_TRACE(::testing::Message() << "pair=" << a.shape.index() << ',' << b.shape.index());
				const float offset = static_cast<float>(a.half.x + b.half.x + a.radius + b.radius - 0.125);
				const auto shifted = frame * Matrix4x4::translation(offset, 0, 0);
				const auto hit = cast(a.shape, frame, b.shape, shifted, {});
				ASSERT_EQ(hit.status, Status::InitialOverlap);
				ASSERT_TRUE(hit.normal && hit.penetrationDepth && hit.witness);
				EXPECT_NEAR(*hit.penetrationDepth, 0.125, 1e-5);
				const auto direction = frame * Vector4{-1, 0, 0, 0};
				EXPECT_NEAR(hit.normal->dot(Point{direction.x, direction.y, direction.z}), 1, 1e-5);
				const double depth = *hit.penetrationDepth;
				const auto translation = *hit.normal * Point{depth + 0.001, depth + 0.001, depth + 0.001};
				const auto separated = Matrix4x4::translation(Vector3(translation)) * frame;
				EXPECT_EQ(cast(a.shape, separated, b.shape, shifted, {}).status, Status::Miss);
			}
		}
	}
}
