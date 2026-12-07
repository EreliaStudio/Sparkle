#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <random>

#include "../../../Common/collision/mesh_fixtures.hpp"
#include "../../../../src/collision/shape_cast_algorithm.hpp"
#include "../../../Common/collision/shape_cast_oracles.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;
	using namespace sparkle_test::collision;




	TEST(ShapeCastPropertyTest, RotatedBoxesMatchIndependentProjectionIntervals)
	{
		const sparkle_test::collision::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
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
		const sparkle_test::collision::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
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
		const sparkle_test::collision::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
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
		const sparkle_test::collision::Sphere sphere{};
		const auto start = Matrix4x4::translation(1000000, -1000000, 1000000);
		const auto target = Matrix4x4::translation(1000005, -1000000, 1000000);
		const auto hit = cast(sphere, start, sphere, target, {1000000, 0, 0});
		ASSERT_EQ(hit.status, Status::Impact);
		EXPECT_NEAR(hit.distance, 4, 1e-9);
		EXPECT_NEAR(hit.time, 4e-6, 1e-12);
		EXPECT_EQ(cast(sphere, start, sphere, target, {1e-12, 0, 0}).status, Status::Miss);
	}


	TEST(ShapeCastPropertyTest, NearlySingularAffineTransforms)
	{
		const sparkle_test::collision::Box box{};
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
		const sparkle_test::collision::Capsule capsule{{}, 0.5f, 1};
		const sparkle_test::collision::Sphere sphere{{}, 0.25f};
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


	TEST(ShapeCastPropertyTest, AlmostParallelBoxesPreserveImpactTime)
	{
		const sparkle_test::collision::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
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


	// Fault-injection test of the internal support-map failure boundary.
	// Public inputs remain validated and cannot supply this invalid map.

	TEST(ShapeCastPropertyTest, SeededObliqueSweepsMatchSAT)
	{
		const sparkle_test::collision::Box a{{}, {1, 2, 1}}, b{{}, {2, 1, 1}};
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
		const sparkle_test::collision::Box a{{0.125f, 0, 0}, {1, 2, 1}}, b{{}, {2, 1, 1}};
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



}
