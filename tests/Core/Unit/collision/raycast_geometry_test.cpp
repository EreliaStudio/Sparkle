#include <gtest/gtest.h>

#include <cmath>

#include "../../../Common/collision/mesh_fixtures.hpp"
#include "collision/mesh_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "math/camera_3d.hpp"
#include "system/services.hpp"

TEST(RaycastGeometryTest, RayPointAndClosedDistanceRange)
{
	const spk::Geometry::Ray ray({1, 2, 3}, {0, 3, 4}, 5);
	EXPECT_EQ(ray.pointAt(0), spk::Vector3(1, 2, 3));
	EXPECT_EQ(ray.pointAt(5), spk::Vector3(1, 5, 7));
	spk::EngineHeadless engine;
	spk::Entity3D body("box");
	auto &box = sparkle_test::collision::addMesh(body, sparkle_test::collision::Box{});
	body.transform().place({0, 0, -3});
	engine.addEntity(&body);
	const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({}, {0, 0, -2}, 2.5));
	ASSERT_TRUE(hit);
	EXPECT_EQ(hit->participant.collider, &box);
	EXPECT_EQ(hit->point, spk::Vector3(0, 0, -2.5f));
	EXPECT_EQ(hit->normal, spk::Vector3(0, 0, 1));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({}, {0, 0, -1}, 2.49)));
}

TEST(RaycastGeometryTest, SphereTangencyAndAffineNormal)
{
	spk::EngineHeadless engine;
	spk::Entity3D body("ellipsoid");
	auto &sphere = sparkle_test::collision::addMesh(body, sparkle_test::collision::Sphere{});
	sphere.bind(sparkle_test::collision::Sphere{{}, 1});
	body.transform().rescale({-2, 1, 0.5f});
	engine.addEntity(&body);
	const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({-5, 0, 0}, {1, 0, 0}, 10));
	ASSERT_TRUE(hit);
	EXPECT_DOUBLE_EQ(hit->distance, 3);
	EXPECT_EQ(hit->normal, spk::Vector3(-1, 0, 0));
	const auto tangent = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({-5, 1, 0}, {1, 0, 0}, 10));
	ASSERT_TRUE(tangent);
	EXPECT_NEAR(tangent->distance, 5, 1e-8);
	EXPECT_EQ(tangent->normal, spk::Vector3(0, 1, 0));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({-5, 1.01f, 0}, {1, 0, 0}, 10)));
	const auto oblique = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({-5, 0.6f, 0}, {1, 0, 0}, 10));
	ASSERT_TRUE(oblique);
	EXPECT_NEAR(oblique->distance, 3.4, 1e-6);
	EXPECT_NEAR(oblique->normal.x, -0.4 / std::sqrt(0.52), 1e-6);
	EXPECT_NEAR(oblique->normal.y, 0.6 / std::sqrt(0.52), 1e-6);
}

TEST(RaycastGeometryTest, CapsuleSideCapAndInterior)
{
	spk::EngineHeadless engine;
	spk::Entity3D body("capsule");
	auto &capsule = sparkle_test::collision::addMesh(body, sparkle_test::collision::Capsule{});
	capsule.bind(sparkle_test::collision::Capsule{{}, 1, 2});
	engine.addEntity(&body);
	const auto side = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({-4, 0, 0}, {1, 0, 0}, 10));
	const auto cap = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({0, 5, 0}, {0, -1, 0}, 10));
	const auto inside = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({}, {0, 1, 0}, 10));
	ASSERT_TRUE(side);
	ASSERT_TRUE(cap);
	ASSERT_TRUE(inside);
	EXPECT_DOUBLE_EQ(side->distance, 3);
	EXPECT_DOUBLE_EQ(cap->distance, 2);
	EXPECT_DOUBLE_EQ(inside->distance, 3);
	EXPECT_EQ(side->normal, spk::Vector3(-1, 0, 0));
	EXPECT_EQ(cap->normal, spk::Vector3(0, 1, 0));
	EXPECT_EQ(inside->normal, spk::Vector3(0, 1, 0));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({-4, 2.9f, 0.9f}, {1, 0, 0}, 10)));
}

TEST(RaycastGeometryTest, RotatedBoxAndInteriorExit)
{
	spk::EngineHeadless engine;
	spk::Entity3D body("box");
	auto &box = sparkle_test::collision::addMesh(body, sparkle_test::collision::Box{});
	box.bind(sparkle_test::collision::Box{{}, {4, 2, 1}});
	body.transform().setEulerRotation({0, 0, 90});
	engine.addEntity(&body);
	const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({-5, 0, 0}, {1, 0, 0}, 10));
	const auto inside = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({}, {0, 1, 0}, 10));
	ASSERT_TRUE(hit);
	ASSERT_TRUE(inside);
	EXPECT_NEAR(hit->distance, 4, 1e-5);
	EXPECT_NEAR(hit->normal.x, -1, 1e-5);
	EXPECT_NEAR(inside->distance, 2, 1e-5);
}

TEST(RaycastGeometryTest, MeshTwoSidedCoplanarAndDegenerate)
{
	spk::EngineHeadless engine;
	spk::Entity3D body("mesh");
	auto &collider = body.addComponent<spk::MeshCollider>();
	spk::Geometry::Mesh::Builder builder;
	const auto a = builder.addVertex({0, 0, 0});
	const auto b = builder.addVertex({2, 0, 0});
	const auto c = builder.addVertex({0, 2, 0});
	builder.addTriangle(a, b, c);
	const auto d = builder.addVertex({4, 0, 0});
	const auto e = builder.addVertex({5, 0, 0});
	const auto f = builder.addVertex({6, 0, 0});
	builder.addTriangle(d, e, f);
	collider.bind(std::move(builder).build());
	engine.addEntity(&body);
	for (const float sign : {-1.0f, 1.0f})
	{
		const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({0.25f, 0.25f, sign}, {0, 0, -sign}, 2));
		ASSERT_TRUE(hit);
		EXPECT_DOUBLE_EQ(hit->distance, 1);
		EXPECT_EQ(hit->normal, spk::Vector3(0, 0, sign));
	}
	const auto coplanar = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({-1, 0.25f, 0}, {1, 0, 0}, 5));
	ASSERT_TRUE(coplanar);
	EXPECT_DOUBLE_EQ(coplanar->distance, 1);
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({5, 0, 1}, {0, 0, -1}, 2)));
}

TEST(RaycastGeometryTest, CameraOffCenterAndWorldRotation)
{
	spk::Camera3D camera;
	camera.setPosition({3, 4, 5});
	camera.lookAt({8, 4, 5});
	camera.setPerspective(1.04719755f, 1, 0.1f, 30);
	const spk::Rect2D viewport{.anchor = {20, 40}, .size = {101, 101}};
	const auto center = camera.ray({70, 90}, viewport);
	const auto corner = camera.ray({20, 40}, viewport);
	ASSERT_TRUE(center);
	ASSERT_TRUE(corner);
	EXPECT_NEAR(center->direction().x, 1, 1e-6);
	EXPECT_NEAR(center->origin().x, 3.1, 1e-5);
	EXPECT_GT(corner->direction().y, 0);
	EXPECT_FALSE(camera.ray({121, 90}, viewport));
	camera.setOrthographic(-2, 2, -2, 2, 0.1f, 30);
	const auto left = camera.ray({20, 90}, viewport);
	const auto right = camera.ray({120, 90}, viewport);
	ASSERT_TRUE(left);
	ASSERT_TRUE(right);
	EXPECT_EQ(left->direction(), right->direction());
	EXPECT_GT((left->origin() - right->origin()).length(), 3.9);
}
