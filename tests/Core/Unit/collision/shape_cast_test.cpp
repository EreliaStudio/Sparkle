#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <stdexcept>

#include "../../../Common/collision/mesh_fixtures.hpp"
#include "collision/shape_cast.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;

	TEST(ShapeCastTest, AllPrimitivePairsCrossThinObstacle)
	{
		const auto identity = Matrix4x4::identity();
		const spk::Geometry::Mesh moving[] = {sparkle_test::collision::Box{}, sparkle_test::collision::Sphere{}, sparkle_test::collision::Capsule{}};
		const spk::Geometry::Mesh obstacles[] = {sparkle_test::collision::Box{{5, 0, 0}, {0.02f, 1, 1}}, sparkle_test::collision::Sphere{{5, 0, 0}, 0.01f}, sparkle_test::collision::Capsule{{5, 0, 0}, 0.01f, 0.5f}};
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
		const sparkle_test::collision::Box wall{{}, {0.02f, 2, 2}};
		const sparkle_test::collision::Sphere sphere{};
		for (const float height : {-1.8f + 0.3f, -1.5f, 1.5f})
		{
			const auto hit = cast(sphere, Matrix4x4::translation(-4, height, 0), wall, identity, {9, 0, 0});
			ASSERT_EQ(hit.status, Status::Impact);
			EXPECT_NEAR(hit.distance, 3.99, 5e-4);
			ASSERT_TRUE(hit.normal);
			// Several faces meet at the obstacle corner. A blocking axis
			// can be horizontal or point toward the grazing side.
			EXPECT_NEAR(hit.normal->length(), 1, 1e-8);
			EXPECT_LE(hit.normal->x, 0);
			EXPECT_GE(hit.normal->y * height, 0);
			ASSERT_TRUE(hit.witness);
			EXPECT_LT((hit.witness->moving - hit.witness->obstacle).length(), 1e-6);
			EXPECT_NEAR(hit.witness->obstacle.x, -0.01, 1e-7);
			EXPECT_NEAR(hit.witness->obstacle.y, std::copysign(1, height), 1e-7);
		}
		EXPECT_EQ(cast(sphere, Matrix4x4::translation(-4, -1.5001f, 0), wall, identity, {9, 0, 0}).status, Status::Miss);
	}

	TEST(ShapeCastTest, EngineQueriesDoNotChangeContactState)
	{
		EngineHeadless engine;
		Entity3D source("source"), near("near"), far("far");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		auto &nearCollider = sparkle_test::collision::addMesh(near, sparkle_test::collision::Box{});
		sparkle_test::collision::addMesh(far, sparkle_test::collision::Box{});
		near.transform().place({3, 0, 0});
		far.transform().place({6, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&near);
		engine.addEntity(&far);
		int notifications = 0;
		auto aabb = moving.OnAABBIntersect().subscribe(Collision::Status::Entry, [&](const CollisionHit &) {
			++notifications;
		});
		auto contact = moving.OnContact().subscribe(Collision::Status::Entry, [&](const CollisionHit &) {
			++notifications;
		});
		auto penetration = moving.OnPenetration().subscribe(Collision::Status::Entry, [&](const CollisionHit &) {
			++notifications;
		});
		const auto before = moving.boundingBox();
		const auto hits = spk::services(&engine)->shapeCast->all(moving, {10, 0, 0});
		ASSERT_TRUE(hits.unresolved.empty());
		ASSERT_EQ(hits.hits.size(), 2u);
		EXPECT_EQ(hits.hits.front().participant.collider, &nearCollider);
		EXPECT_NEAR(hits.hits.front().geometry.distance, 2, 1e-6);
		EXPECT_EQ(spk::services(&engine)->shapeCast->cast(moving, {10, 0, 0}).hits.size(), 1u);
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(moving, {10, 0, 0}), ShapeCastAnyResult::Hit);
		EXPECT_EQ(moving.boundingBox(), before);
		EXPECT_EQ(moving.collisionContactCount(), 0u);
		EXPECT_EQ(notifications, 0);
		EXPECT_EQ(spk::services(&engine)->colliders->count(), 3u);
		nearCollider.deactivate();
		EXPECT_EQ(spk::services(&engine)->shapeCast->all(moving, {10, 0, 0}).hits.size(), 1u);
	}

	// Analytic rounded-box cross-section, independent of the production
	// interval solver. Include the face, edge, corner and clear-miss regions.

	TEST(ShapeCastTest, EndpointContactAndMotionAway)
	{
		const auto identity = Matrix4x4::identity();
		const sparkle_test::collision::Sphere a{}, b{{5, 0, 0}, 0.5f};
		const auto end = cast(a, identity, b, identity, {4, 0, 0});
		ASSERT_EQ(end.status, Status::Impact);
		EXPECT_DOUBLE_EQ(end.time, 1);
		EXPECT_EQ(cast(a, identity, b, identity, {3.999, 0, 0}).status, Status::Miss);
		EXPECT_EQ(cast(a, identity, b, identity, {-10, 0, 0}).status, Status::Miss);
		const auto touching = cast(a, Matrix4x4::translation(4, 0, 0), b, identity, {-10, 0, 0});
		EXPECT_EQ(touching.status, Status::InitialContact);
		EXPECT_DOUBLE_EQ(touching.time, 0);
		EXPECT_FALSE(touching.penetrationDepth);
	}

	TEST(ShapeCastTest, NonuniformReflectedSphereUsesAffineGeometry)
	{
		auto affine = Matrix4x4::identity();
		affine[0][0] = -2;
		affine[1][1] = 0.5f;
		const sparkle_test::collision::Sphere sphere{};
		const sparkle_test::collision::Box wall{{5, 0, 0}, {2, 4, 4}};
		const auto identity = Matrix4x4::identity();
		const auto hit = cast(sphere, affine, wall, identity, {10, 0, 0});
		ASSERT_EQ(hit.status, Status::Impact);
		EXPECT_NEAR(hit.distance, 3, 1e-5);
		ASSERT_TRUE(hit.normal);
		EXPECT_NEAR(hit.normal->x, -1, 1e-5);
		const auto initial = bounds(sphere, affine);
		EXPECT_NEAR(initial.minimum.x, -1, 1e-6);
		EXPECT_NEAR(initial.maximum.y, 0.25, 1e-6);
		const auto swept = sweptBounds(initial, {-3, 4, -2});
		EXPECT_TRUE(swept.contains(initial));
		EXPECT_TRUE(swept.contains(Vector3{-4, 4.25f, -2.5f}));
	}
}
