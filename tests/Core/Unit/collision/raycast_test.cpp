#include <gtest/gtest.h>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "math/camera_3d.hpp"

TEST(RaycastTest, FindsExactPrimitiveHitsInDistanceOrder)
{
	spk::EngineHeadless engine;
	spk::Entity3D farEntity("far"), nearEntity("near"), capsule("capsule");
	auto &a = farEntity.addComponent<spk::BoxCollider>();
	auto &b = nearEntity.addComponent<spk::SphereCollider>();
	auto &c = capsule.addComponent<spk::CapsuleCollider>();
	farEntity.transform().place({0, 0, -5});
	nearEntity.transform().place({0, 0, -2});
	capsule.transform().place({0, 0, -8});
	engine.addEntity(&farEntity);
	engine.addEntity(&nearEntity);
	engine.addEntity(&capsule);
	const spk::Geometry::Ray ray({}, {0, 0, -1}, 10);
	const auto hit = engine.raycast(ray);
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(hit->participant.collider, &b);
	EXPECT_NEAR(hit->distance, 1.5, 1e-6);
	EXPECT_EQ(hit->normal, spk::Vector3(0, 0, 1));
	const auto hits = engine.raycastAll(ray);
	ASSERT_EQ(hits.size(), 3u);
	EXPECT_EQ(hits[1].participant.collider, &a);
	EXPECT_EQ(hits[2].participant.collider, &c);
	EXPECT_TRUE(engine.raycastAny(ray));
	EXPECT_FALSE(engine.raycastAny(spk::Geometry::Ray({}, {0, 0, 1}, 10)));
	EXPECT_FALSE(engine.raycastAny(spk::Geometry::Ray({}, {0, 0, -1}, 1)));
	const auto excluded = engine.raycast(ray, {}, &nearEntity);
	ASSERT_TRUE(excluded.has_value());
	EXPECT_EQ(excluded->participant.collider, &a);
}

TEST(RaycastTest, RejectsMeshBoundsFalsePositiveAndUsesNearestTriangle)
{
	spk::EngineHeadless engine;
	spk::Entity3D object("mesh");
	auto &collider = object.addComponent<spk::MeshCollider>();
	spk::Geometry::Mesh::Builder builder;
	for (std::size_t i = 0; i < 64; ++i)
	{
		const float x = static_cast<float>(i) * 4;
		const auto a = builder.addVertex({x, 0, -2});
		const auto b = builder.addVertex({x + 2, 0, -2});
		const auto c = builder.addVertex({x, 2, -2});
		builder.addTriangle(a, b, c);
	}
	collider.bind(std::move(builder).build());
	engine.addEntity(&object);
	const auto hit = engine.raycast(spk::Geometry::Ray({0.25f, 0.25f, 0}, {0, 0, -1}, 10));
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(hit->participant.collider, &collider);
	EXPECT_DOUBLE_EQ(hit->distance, 2);
	EXPECT_FALSE(engine.raycastAny(spk::Geometry::Ray({1.9f, 1.9f, 0}, {0, 0, -1}, 10)));
}

TEST(RaycastTest, CameraPixelPicksNearestObject)
{
	spk::EngineHeadless engine;
	spk::Entity3D object("sphere");
	auto &collider = object.addComponent<spk::SphereCollider>();
	object.transform().place({0, 0, -5});
	engine.addEntity(&object);
	spk::Camera3D camera;
	const spk::Rect2D viewport{.anchor = {10, 20}, .size = {101, 101}};
	for (const auto mode : {spk::Camera3D::ProjectionMode::Perspective, spk::Camera3D::ProjectionMode::Orthographic})
	{
		camera.setProjectionMode(mode);
		const auto ray = camera.ray({60, 70}, viewport);
		ASSERT_TRUE(ray.has_value());
		const auto hit = engine.raycast(*ray);
		ASSERT_TRUE(hit.has_value());
		EXPECT_EQ(hit->participant.collider, &collider);
		EXPECT_NEAR(hit->point.z, -4.5, 1e-5);
		EXPECT_FALSE(camera.ray({9, 20}, viewport).has_value());
	}
}
