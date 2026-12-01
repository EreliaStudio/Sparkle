#include <gtest/gtest.h>

#include <memory>
#include <random>
#include <vector>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/collision_system.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"

TEST(SceneIndexTest, SeededRayRegionAndCastQueriesMatchLinearReference)
{
	using namespace spk;
	using namespace spk::Geometry;
	EngineHeadless engine;
	std::mt19937 random(4318);
	std::uniform_real_distribution<float> position(-20.0f, 20.0f);
	std::vector<std::unique_ptr<Entity3D>> objects;
	for (std::size_t i = 0; i < 256; ++i)
	{
		auto entity = std::make_unique<Entity3D>("Collider");
		engine.addEntity(entity.get());
		entity->transform().place({position(random), position(random), position(random)});
		switch (i % 3)
		{
		case 0:
			(void)entity->addBehaviour<SphereCollider>();
			break;
		case 1:
			(void)entity->addBehaviour<BoxCollider>();
			break;
		default:
			(void)entity->addBehaviour<CapsuleCollider>();
			break;
		}
		objects.push_back(std::move(entity));
	}
	auto &collision = engine.addSystem<CollisionSystem>();
	const auto linear = collision.capture(CollisionSystem::IndexPolicy::Linear);
	const auto indexed = collision.capture(CollisionSystem::IndexPolicy::Indexed);
	EXPECT_FALSE(linear.indexed());
	EXPECT_TRUE(indexed.indexed());
	EXPECT_GT(indexed.sceneIndexBytes(), 0u);
	EXPECT_TRUE(collision.capture().indexed());
	for (int i = 0; i < 100; ++i)
	{
		const Vector origin{position(random), position(random), position(random)};
		const Ray ray(origin, {1, 0.3, -0.5}, 50);
		const auto a = linear.raycastAll(ray);
		const auto b = indexed.raycastAll(ray);
		ASSERT_EQ(a.status, b.status);
		ASSERT_EQ(a.hitContainer.size(), b.hitContainer.size());
		for (std::size_t j = 0; j < a.hitContainer.size(); ++j)
		{
			EXPECT_EQ(a.hitContainer[j].collider, b.hitContainer[j].collider);
			EXPECT_DOUBLE_EQ(a.hitContainer[j].intersection.distance, b.hitContainer[j].intersection.distance);
		}
		const auto aClosest = linear.raycast(ray);
		const auto bClosest = indexed.raycast(ray);
		ASSERT_EQ(aClosest.hit.has_value(), bClosest.hit.has_value());
		if (aClosest.hit)
		{
			EXPECT_EQ(aClosest.hit->collider, bClosest.hit->collider);
		}
		const auto aAny = linear.raycastAny(ray);
		const auto bAny = indexed.raycastAny(ray);
		ASSERT_EQ(aAny.hit.has_value(), bAny.hit.has_value());
		if (aAny.hit)
		{
			EXPECT_EQ(aAny.hit->collider, bAny.hit->collider);
		}
		const Sphere sphere{origin, 2.0};
		const auto c = linear.overlap(sphere);
		const auto d = indexed.overlap(sphere);
		ASSERT_EQ(c.status, d.status);
		ASSERT_EQ(c.hitContainer.size(), d.hitContainer.size());
		for (std::size_t j = 0; j < c.hitContainer.size(); ++j)
		{
			EXPECT_EQ(c.hitContainer[j].collider, d.hitContainer[j].collider);
		}
		const auto e = linear.cast(sphere, {5, 0, 0});
		const auto f = indexed.cast(sphere, {5, 0, 0});
		ASSERT_EQ(e.status, f.status);
		EXPECT_DOUBLE_EQ(e.safeFraction, f.safeFraction);
		ASSERT_EQ(e.hitContainer.size(), f.hitContainer.size());
		for (std::size_t j = 0; j < e.hitContainer.size(); ++j)
		{
			EXPECT_EQ(e.hitContainer[j].collider, f.hitContainer[j].collider);
		}
	}
}

TEST(SceneIndexTest, MeshBoundsAndOldViewsRemainValidAfterMovement)
{
	spk::EngineHeadless engine;
	spk::Entity3D surface("Surface");
	engine.addEntity(&surface);
	spk::TriangleMesh::Builder builder;
	(void)builder.addVertex({0, 0, 0});
	(void)builder.addVertex({2, 0, 0});
	(void)builder.addVertex({0, 0, 2});
	builder.addTriangle(0, 1, 2);
	surface.addBehaviour<spk::MeshCollider>().bind(std::move(builder).build());
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto old = collision.capture(spk::CollisionSystem::IndexPolicy::Indexed);
	const spk::Geometry::Ray ray({0.25, 2, 0.25}, {0, -1, 0}, 4);
	ASSERT_TRUE(old.raycast(ray).hit);
	surface.transform().place({10, 0, 0});
	const auto current = collision.capture(spk::CollisionSystem::IndexPolicy::Indexed);
	EXPECT_FALSE(current.raycast(ray).hit);
	EXPECT_TRUE(old.raycast(ray).hit);
}
