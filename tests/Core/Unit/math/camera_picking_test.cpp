#include <gtest/gtest.h>

#include <cmath>
#include <stdexcept>

#include "collision/collision_system.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"
#include "math/camera_3d.hpp"

TEST(CameraPickingTest, PerspectiveCenterRayRespectsClippingAndViewportOffset)
{
	spk::Camera3D camera;
	camera.setPerspective(1.0f, 1.0f, 0.5f, 20.0f);
	camera.setPosition({1, 2, 3});
	spk::Rect2D viewport;
	viewport.anchor = {20, 40};
	viewport.size = {101, 101};
	const auto ray = camera.screenPointToRay({70, 90}, viewport);
	EXPECT_NEAR(ray.origin().x, 1.0, 1e-6);
	EXPECT_NEAR(ray.origin().y, 2.0, 1e-6);
	EXPECT_NEAR(ray.origin().z, 2.5, 1e-6);
	EXPECT_NEAR(ray.direction().z, -1.0, 1e-12);
	EXPECT_NEAR(ray.distance(), 19.5, 1e-4);
	const auto upperLeft = camera.screenPointToRay({20, 40}, viewport);
	EXPECT_LT(upperLeft.direction().x, 0.0);
	EXPECT_GT(upperLeft.direction().y, 0.0);
	EXPECT_THROW((void)camera.screenPointToRay({19, 40}, viewport), std::invalid_argument);
	EXPECT_THROW((void)camera.screenPointToRay({121, 40}, viewport), std::invalid_argument);
}

TEST(CameraPickingTest, OrthographicRaysAreParallelWithDistinctOrigins)
{
	spk::Camera3D camera;
	camera.setOrthographic(-2, 2, -1, 1, 1, 11);
	spk::Rect2D viewport;
	viewport.size = {100, 100};
	const auto left = camera.screenPointToRay({0, 50}, viewport);
	const auto right = camera.screenPointToRay({99, 50}, viewport);
	EXPECT_NEAR(left.origin().x, -1.98, 1e-6);
	EXPECT_NEAR(right.origin().x, 1.98, 1e-6);
	EXPECT_EQ(left.direction(), right.direction());
	EXPECT_NEAR(left.distance(), 10.0, 1e-6);
	EXPECT_THROW((void)camera.screenPointToRay({0, 0}, spk::Rect2D{}), std::invalid_argument);
}

TEST(CameraPickingTest, CapturedCameraRaySelectsNearestPhysicalCollider)
{
	spk::EngineHeadless engine;
	spk::Entity3D near("Near");
	spk::Entity3D far("Far");
	engine.addEntity(&near);
	engine.addEntity(&far);
	near.transform().place({0, 0, -4});
	far.transform().place({0, 0, -8});
	auto &first = near.addComponent<spk::SphereCollider>();
	(void)far.addComponent<spk::SphereCollider>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	spk::Camera3D camera;
	camera.setPerspective(1.0f, 1.0f, 1.0f, 20.0f);
	const spk::Camera3D captured = camera;
	const auto view = collision.capture();
	camera.setPosition({100, 0, 0});
	spk::Rect2D viewport;
	viewport.size = {101, 101};
	const auto ray = captured.screenPointToRay({50, 50}, viewport);
	const auto result = view.raycast(ray);
	ASSERT_EQ(result.status, spk::CollisionSystem::Status::Complete);
	ASSERT_TRUE(result.hit);
	EXPECT_EQ(collision.resolve(result.hit->collider), &first);
	EXPECT_NEAR(result.hit->intersection.distance, 2.5, 1e-6);
}
