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
