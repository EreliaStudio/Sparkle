#include <gtest/gtest.h>

#include <cmath>

#include "core/geometry/camera_3d.hpp"
#include "core/geometry/primitive_mesh.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/collision/model_3d_collider.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"

TEST(RaycastTest, FindsMeshHitsInDistanceOrder)
{
	spk::Simulation engine;
	spk::Entity3D farEntity("far"), nearEntity("near"), capsule("capsule");
	auto &a = farEntity.addComponent<spk::MeshCollider>();
	auto &b = nearEntity.addComponent<spk::MeshCollider>();
	auto &c = capsule.addComponent<spk::MeshCollider>();
	a.bind(spk::Geometry::Primitives::sphere({}, 0.5f));
	b.bind(spk::Geometry::Primitives::cube({}, 1));
	c.bind(spk::Geometry::Primitives::capsule({}, 0.5f, 0.5f));
	farEntity.transform().place({0, 0, -5});
	nearEntity.transform().place({0, 0, -2});
	capsule.transform().place({0, 0, -8});
	engine.addEntity(&farEntity);
	engine.addEntity(&nearEntity);
	engine.addEntity(&capsule);
	const spk::Geometry::Ray ray({}, {0, 0, -1}, 10);
	const auto hit = spk::services(&engine)->raycast->cast(ray);
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(hit->participant.collider, &b);
	EXPECT_NEAR(hit->distance, 1.5, 1e-6);
	EXPECT_EQ(hit->normal, spk::Vector3(0, 0, 1));
	const auto hits = spk::services(&engine)->raycast->all(ray);
	ASSERT_EQ(hits.size(), 3u);
	EXPECT_EQ(hits[1].participant.collider, &a);
	EXPECT_EQ(hits[2].participant.collider, &c);
	EXPECT_TRUE(spk::services(&engine)->raycast->any(ray));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({}, {0, 0, 1}, 10)));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({}, {0, 0, -1}, 1)));
	const auto excluded = spk::services(&engine)->raycast->cast(ray, {}, &nearEntity);
	ASSERT_TRUE(excluded.has_value());
	EXPECT_EQ(excluded->participant.collider, &a);
}

TEST(RaycastTest, RejectsMeshBoundsFalsePositiveAndUsesNearestTriangle)
{
	spk::Simulation engine;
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
	const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({0.25f, 0.25f, 0}, {0, 0, -1}, 10));
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(hit->participant.collider, &collider);
	EXPECT_DOUBLE_EQ(hit->distance, 2);
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({1.9f, 1.9f, 0}, {0, 0, -1}, 10)));
}

TEST(RaycastTest, CameraPixelPicksNearestObject)
{
	spk::Simulation engine;
	spk::Entity3D object("sphere");
	auto &collider = object.addComponent<spk::MeshCollider>();
	collider.bind(spk::Geometry::Primitives::cube({}, 1));
	object.transform().place({0, 0, -5});
	engine.addEntity(&object);
	spk::Camera3D camera;
	const spk::Rect2D viewport{.anchor = {10, 20}, .size = {101, 101}};
	for (const auto mode : {spk::Camera3D::ProjectionMode::Perspective, spk::Camera3D::ProjectionMode::Orthographic})
	{
		camera.setProjectionMode(mode);
		const auto ray = camera.ray({60, 70}, viewport);
		ASSERT_TRUE(ray.has_value());
		const auto hit = spk::services(&engine)->raycast->cast(*ray);
		ASSERT_TRUE(hit.has_value());
		EXPECT_EQ(hit->participant.collider, &collider);
		EXPECT_NEAR(hit->point.z, -4.5, 1e-5);
		EXPECT_FALSE(camera.ray({9, 20}, viewport).has_value());
	}
}

TEST(RaycastTest, ReportsModelElementIdentityAndIgnoresInactiveCollider)
{
	spk::Model3D::Blueprint::Builder builder;
	auto &element = builder.setRoot<spk::Model3D::Blueprint::Element>("surface");
	element.addCollisionGeometry(spk::Geometry::Primitives::cube({}, 1));
	element.addCollisionGeometry(spk::Geometry::Primitives::cube({0, 0, -2}, 1));
	spk::Model3D::ObjectBase model(builder.build());
	spk::Simulation engine;
	spk::Entity3D object("model");
	auto &collider = object.addComponent<spk::Model3DCollider>();
	collider.bind(&model);
	object.transform().place({0, 0, -3});
	engine.addEntity(&object);
	const spk::Geometry::Ray ray({}, {0, 0, -1}, 10);
	const auto hits = spk::services(&engine)->raycast->all(ray);
	ASSERT_EQ(hits.size(), 2u);
	EXPECT_EQ(hits[0].participant.collider, &collider);
	EXPECT_EQ(hits[0].participant.elementName, "surface");
	EXPECT_EQ(hits[0].participant.geometryIndex, 0u);
	EXPECT_EQ(hits[1].participant.geometryIndex, 1u);
	EXPECT_NEAR(hits[0].distance, 2.5, 1e-6);
	EXPECT_NEAR(hits[1].distance, 4.5, 1e-6);
	collider.deactivate();
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray));
	collider.activate();
	EXPECT_TRUE(spk::services(&engine)->raycast->any(ray));
	collider.bind(nullptr);
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray));
}

TEST(RaycastTest, InsideFacetedSphereRejectsBackFaces)
{
	spk::Simulation engine;
	spk::Entity3D object("sphere");
	auto &collider = object.addComponent<spk::MeshCollider>();
	collider.bind(spk::Geometry::Primitives::sphere({}, 2, 4, 1));
	engine.addEntity(&object);
	const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({}, {1, 1, 1}, 3));
	EXPECT_FALSE(hit);
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({}, {1, 1, 1}, 3)));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({}, {1, 1, 1}, 1)));
}
