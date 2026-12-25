#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <numbers>

#include "core/base/exception.hpp"
#include "core/geometry/camera_3d.hpp"
#include "engine/ecs/registry.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs3d/transform3d.hpp"
#include "engine/light/channel.hpp"
#include "engine/light/directional.hpp"
#include "engine/light/point.hpp"
#include "engine/light/scene.hpp"

TEST(LightSceneTest, OwnsRegistrationOrderCaptureAndChannelInvalidation)
{
	spk::Simulation simulation;
	spk::Light::Scene *scene = spk::services(&simulation)->lightScene;
	ASSERT_NE(scene, nullptr);

	spk::Light::Channel channel(*scene);
	spk::Camera3D camera;
	camera.setPerspective(std::numbers::pi_v<float> / 2.0f, 1.0f, 0.1f, 100.0f);
	scene->attachChannel(channel, nullptr);

	spk::Entity3D lightEntity("light");
	lightEntity.transform().place({0.0f, 0.0f, -5.0f});
	auto &point = lightEntity.addComponent<spk::Light::Point>();
	auto &directional = lightEntity.addComponent<spk::Light::Directional>();
	simulation.addEntity(&lightEntity);

	EXPECT_EQ(point.registrationOrder(), 1u);
	EXPECT_EQ(directional.registrationOrder(), 2u);
	const auto selection = channel.acquire(camera, 1);
	ASSERT_NE(selection, nullptr);
	EXPECT_EQ(selection->local.size(), 1u);
	EXPECT_EQ(selection->directional.size(), 1u);
	EXPECT_EQ(selection->local.front().registrationOrder, 1u);

	const auto recordedGeneration = channel.generation();
	point.setIntensity(2.0f);
	EXPECT_GT(channel.generation(), recordedGeneration);
	point.setIntensity(2.0f);
	EXPECT_EQ(channel.generation(), recordedGeneration + 1u);

	const auto captured = scene->captureCandidates(camera);
	EXPECT_EQ(captured.size(), 2u);

	channel.close();
	EXPECT_TRUE(channel.isClosed());
	EXPECT_THROW(static_cast<void>(channel.acquire(camera, 2)), spk::Exception);
	simulation.removeEntity(&lightEntity);
}

TEST(LightSceneTest, ServicesLightSceneLifetimeIsClearedWithTheSimulation)
{
	auto simulation = std::make_unique<spk::Simulation>();
	const auto services = spk::services(simulation.get());
	ASSERT_NE(services->lightScene, nullptr);
	simulation.reset();
	EXPECT_EQ(services->lightScene, nullptr);
}
