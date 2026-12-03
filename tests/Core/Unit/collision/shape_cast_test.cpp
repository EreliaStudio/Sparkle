#include <gtest/gtest.h>

#include "collision/box_collider.hpp"
#include "collision/shape_cast.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;

	TEST(ShapeCastTest, AnalyticSphereSphereTimeAndWitness)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Sphere a{{0, 0, 0}, 1}, b{{5, 0, 0}, 1};
		const auto separation = distance(a, identity, b, identity);
		ASSERT_TRUE(separation);
		ASSERT_TRUE(separation->converged);
		EXPECT_NEAR(separation->upper, 3, 1e-9);
		const auto hit = cast(a, identity, b, identity, {10, 0, 0});
		ASSERT_EQ(hit.status, Status::Impact);
		EXPECT_NEAR(hit.time, 0.3, 1e-7);
		EXPECT_NEAR(hit.distance, 3, 1e-6);
		ASSERT_TRUE(hit.normal);
		EXPECT_NEAR(hit.normal->x, -1, 1e-7);
		ASSERT_TRUE(hit.witness);
		EXPECT_NEAR(hit.witness->moving.x, 4, 1e-6);
		EXPECT_NEAR(hit.witness->obstacle.x, 4, 1e-6);
	}

	TEST(ShapeCastTest, InitialContactAndZeroMotion)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Sphere a{{0, 0, 0}, 1}, b{{1, 0, 0}, 1}, c{{4, 0, 0}, 1};
		const auto initial = cast(a, identity, b, identity, {});
		EXPECT_EQ(initial.status, Status::InitialOverlap);
		ASSERT_TRUE(initial.penetrationDepth);
		EXPECT_DOUBLE_EQ(*initial.penetrationDepth, 1);
		EXPECT_EQ(cast(a, identity, c, identity, {}).status, Status::Miss);
	}

	TEST(ShapeCastTest, AllPrimitivePairsCrossThinObstacle)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Shape moving[] = {CollisionGeometry::Box{}, CollisionGeometry::Sphere{}, CollisionGeometry::Capsule{}};
		const CollisionGeometry::Shape obstacles[] = {CollisionGeometry::Box{{5, 0, 0}, {0.02f, 1, 1}}, CollisionGeometry::Sphere{{5, 0, 0}, 0.01f}, CollisionGeometry::Capsule{{5, 0, 0}, 0.01f, 0.5f}};
		for (const auto &a : moving)
		{
			for (const auto &b : obstacles)
			{
				const auto forward = cast(a, identity, b, identity, {100, 0, 0});
				const auto reverse = cast(b, identity, a, identity, {-100, 0, 0});
				ASSERT_EQ(forward.status, Status::Impact);
				ASSERT_EQ(reverse.status, Status::Impact);
				EXPECT_NEAR(forward.distance, 4.49, 1e-5);
				EXPECT_NEAR(reverse.time, forward.time, 1e-7);
			}
		}
	}

	TEST(ShapeCastTest, GrazingThinWallRegression)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Box wall{{}, {0.02f, 2, 2}};
		const CollisionGeometry::Sphere sphere{};
		for (const float height : {-1.8f + 0.3f, -1.5f, 1.5f})
		{
			const auto hit = cast(sphere, Matrix4x4::translation(-4, height, 0), wall, identity, {9, 0, 0});
			ASSERT_EQ(hit.status, Status::Impact);
			EXPECT_NEAR(hit.distance, 3.99, 5e-4);
			ASSERT_TRUE(hit.normal);
			EXPECT_NEAR(std::abs(hit.normal->y), 1, 1e-4);
			ASSERT_TRUE(hit.witness);
			EXPECT_LT((hit.witness->moving - hit.witness->obstacle).length(), 1e-6);
		}
		EXPECT_EQ(cast(sphere, Matrix4x4::translation(-4, -1.5001f, 0), wall, identity, {9, 0, 0}).status, Status::Miss);
	}

	TEST(ShapeCastTest, ConvexPenetrationDepthAndWitness)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Box a{{}, {2, 2, 2}}, b{{1.5f, 0, 0}, {2, 2, 2}};
		const auto overlap = cast(a, identity, b, identity, {});
		ASSERT_EQ(overlap.status, Status::InitialOverlap);
		ASSERT_TRUE(overlap.penetrationDepth);
		ASSERT_TRUE(overlap.normal);
		ASSERT_TRUE(overlap.witness);
		EXPECT_NEAR(*overlap.penetrationDepth, 0.5, 1e-6);
		EXPECT_NEAR(overlap.normal->x, -1, 1e-6);
		EXPECT_NEAR((overlap.witness->moving - overlap.witness->obstacle).length(), 0.5, 1e-6);
		const auto touch = cast(a, identity, b, Matrix4x4::translation(0.5f, 0, 0), {});
		EXPECT_EQ(touch.status, Status::InitialContact);
		ASSERT_TRUE(touch.penetrationDepth);
		EXPECT_NEAR(*touch.penetrationDepth, 0, 1e-6);
	}

	TEST(ShapeCastTest, SphereInsideBoxHasSeparationGeometry)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Box box{{}, {4, 6, 8}};
		const CollisionGeometry::Sphere sphere{{0.5f, 0, 0}, 0.5f};
		const auto hit = cast(sphere, identity, box, identity, {});
		ASSERT_EQ(hit.status, Status::InitialOverlap);
		ASSERT_TRUE(hit.normal);
		ASSERT_TRUE(hit.penetrationDepth);
		EXPECT_NEAR(*hit.penetrationDepth, 2, 1e-9);
		EXPECT_NEAR(hit.normal->x, 1, 1e-9);
	}

	TEST(ShapeCastTest, ShearedBoxPenetration)
	{
		auto shear = Matrix4x4::identity();
		shear[1][0] = 0.5f;
		const CollisionGeometry::Box a{{}, {2, 2, 2}}, b{{1.5f, 0, 0}, {2, 2, 2}};
		const auto overlap = cast(a, shear, b, shear, {});
		ASSERT_EQ(overlap.status, Status::InitialOverlap);
		ASSERT_TRUE(overlap.penetrationDepth);
		ASSERT_TRUE(overlap.normal);
		EXPECT_NEAR(*overlap.penetrationDepth, 0.5 / std::sqrt(1.25), 1e-6);
		EXPECT_NEAR(overlap.normal->x, -1 / std::sqrt(1.25), 1e-6);
		EXPECT_NEAR(overlap.normal->y, 0.5 / std::sqrt(1.25), 1e-6);
	}

	TEST(ShapeCastTest, PenetrationAcrossScales)
	{
		const auto identity = Matrix4x4::identity();
		for (const float scale : {0.001f, 1.0f, 1000.0f})
		{
			SCOPED_TRACE(scale);
			const CollisionGeometry::Box a{{}, {2 * scale, 2 * scale, 2 * scale}}, b{{1.5f * scale, 0, 0}, {2 * scale, 2 * scale, 2 * scale}};
			const auto hit = cast(a, identity, b, identity, {});
			ASSERT_EQ(hit.status, Status::InitialOverlap);
			ASSERT_TRUE(hit.penetrationDepth);
			EXPECT_NEAR(*hit.penetrationDepth, 0.5 * scale, 1e-6 * (std::max)(1.0f, scale));
		}
	}

	TEST(ShapeCastTest, DegeneratePointAndPlane)
	{
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Sphere point{{}, 0};
		const CollisionGeometry::Box plane{{}, {0, 2, 2}};
		const auto hit = cast(point, Matrix4x4::translation(-1, 0, 0), plane, identity, {2, 0, 0});
		ASSERT_EQ(hit.status, Status::Impact);
		EXPECT_NEAR(hit.time, 0.5, 1e-9);
		EXPECT_EQ(cast(point, Matrix4x4::translation(-1, 2, 0), plane, identity, {2, 0, 0}).status, Status::Miss);
	}

	TEST(ShapeCastTest, EngineQueriesDoNotChangeContactState)
	{
		EngineHeadless engine;
		Entity3D source("source"), near("near"), far("far");
		auto &moving = source.addComponent<SphereCollider>();
		auto &nearCollider = near.addComponent<BoxCollider>();
		far.addComponent<BoxCollider>();
		near.transform().place({3, 0, 0});
		far.transform().place({6, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&near);
		engine.addEntity(&far);
		int notifications = 0;
		auto contract = moving.subscribeToCollisionEnter([&](const CollisionHit &) {
			++notifications;
		});
		const auto before = moving.boundingBox();
		const auto hits = engine.shapeCastAll(moving, {10, 0, 0});
		ASSERT_TRUE(hits.unresolved.empty());
		ASSERT_EQ(hits.hits.size(), 2u);
		EXPECT_EQ(hits.hits.front().participant.collider, &nearCollider);
		EXPECT_NEAR(hits.hits.front().geometry.distance, 2, 1e-6);
		EXPECT_EQ(engine.shapeCast(moving, {10, 0, 0}).hits.size(), 1u);
		EXPECT_EQ(engine.shapeCastAny(moving, {10, 0, 0}), ShapeCastAnyResult::Hit);
		EXPECT_EQ(moving.boundingBox(), before);
		EXPECT_EQ(moving.collisionContactCount(), 0u);
		EXPECT_EQ(notifications, 0);
		EXPECT_EQ(engine.registeredColliderCount(), 3u);
		nearCollider.deactivate();
		EXPECT_EQ(engine.shapeCastAll(moving, {10, 0, 0}).hits.size(), 1u);
	}
}
