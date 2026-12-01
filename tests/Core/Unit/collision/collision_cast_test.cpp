#include <gtest/gtest.h>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/collision_system.hpp"
#include "collision/mesh_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"

TEST(CollisionCastTest, EarliestSolidHitExcludesOwnEntity)
{
	spk::EngineHeadless engine;
	spk::Entity3D actor("Actor");
	spk::Entity3D wall("Wall");
	engine.addEntity(&actor);
	engine.addEntity(&wall);
	actor.transform().place({-5, 0, 0});
	auto &body = actor.addBehaviour<spk::CapsuleCollider>();
	(void)actor.addBehaviour<spk::BoxCollider>();
	auto &box = wall.addBehaviour<spk::BoxCollider>();
	box.setHalfExtents({0.01f, 4, 4});
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto view = collision.capture();
	const auto key = collision.key(body);
	ASSERT_TRUE(key);
	const auto region = view.region(*key);
	ASSERT_TRUE(region);
	spk::CollisionSystem::Filter filter;
	filter.sourceCollider = key;
	filter.triggers = false;
	filter.queryOnly = false;
	const auto capsule = std::get<spk::Geometry::Capsule>(*region);
	const auto hit = view.cast(capsule, {10, 0, 0}, filter);
	ASSERT_EQ(hit.status, spk::CollisionSystem::Status::Complete);
	ASSERT_FALSE(hit.hitContainer.empty());
	EXPECT_EQ(hit.hitContainer.front().collider, *collision.key(box));
	EXPECT_NEAR(hit.safeFraction, (5.0 - capsule.radius - 0.01) / 10.0, 1e-6);
}

TEST(CollisionCastTest, MeshSweepReportsTriangleAndWorldNormal)
{
	spk::EngineHeadless engine;
	spk::Entity3D wall("Wall");
	engine.addEntity(&wall);
	wall.transform().rescale({2, 2, 2});
	wall.transform().place({1, 0, 0});
	auto &mesh = wall.addBehaviour<spk::MeshCollider>();
	spk::TriangleMesh::Builder builder;
	(void)builder.addVertex({0, -3, -3});
	(void)builder.addVertex({0, 5, -3});
	(void)builder.addVertex({0, 0, 5});
	builder.addTriangle(0, 1, 2);
	mesh.bind(std::move(builder).build());
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto result = collision.capture().cast(spk::Geometry::Sphere{{-4, 0, 0}, 0.5}, {10, 0, 0});
	ASSERT_EQ(result.status, spk::CollisionSystem::Status::Complete);
	ASSERT_EQ(result.hitContainer.size(), 1u);
	EXPECT_NEAR(result.safeFraction, 0.45, 1e-7);
	EXPECT_EQ(result.hitContainer.front().cast.contact.secondFeature, std::optional<std::size_t>{0});
	EXPECT_NEAR(result.hitContainer.front().cast.contact.normal.x, -1.0, 1e-8);
}
