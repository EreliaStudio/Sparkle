#include <gtest/gtest.h>

#include "collision/box_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"
#include "motion/character_motor.hpp"

namespace
{
	using Motor = spk::CharacterMotor;
	using Capsule = spk::Geometry::Capsule;

	Capsule actor(double x, double y, double z)
	{
		return {{{x, y + 0.3, z}, {x, y + 1.5, z}}, 0.3};
	}
}

TEST(CharacterMotorTest, FallsAndGroundsWithoutGraphics)
{
	spk::EngineHeadless engine;
	spk::Entity3D floor("Floor");
	engine.addEntity(&floor);
	floor.transform().place({0, -0.5f, 0});
	floor.addComponent<spk::BoxCollider>().setHalfExtents({10, 0.5f, 10});
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto view = collision.capture();
	Motor::State state;
	double y = 2.0;
	for (int tick = 0; tick < 120; ++tick)
	{
		const auto result = Motor::step(view, actor(0, y, 0), {}, {}, state, 1.0 / 60.0);
		ASSERT_EQ(result.status, Motor::Status::Complete);
		y += result.displacement.y;
		state = result.state;
	}
	EXPECT_TRUE(state.grounded);
	EXPECT_NEAR(y, 1e-4, 1e-6);
	EXPECT_EQ(state.verticalVelocity, 0.0);
	const auto jump = Motor::step(view, actor(0, y, 0), {}, {{}, true}, state, 1.0 / 60.0);
	ASSERT_EQ(jump.status, Motor::Status::Complete);
	EXPECT_GT(jump.displacement.y, 0.0);
	EXPECT_FALSE(jump.state.grounded);
}

TEST(CharacterMotorTest, SlidesAlongWallAndCannotTunnel)
{
	spk::EngineHeadless engine;
	spk::Entity3D wall("Wall");
	engine.addEntity(&wall);
	wall.addComponent<spk::BoxCollider>().setHalfExtents({0.01f, 5, 50});
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	Motor::Config config;
	config.gravity = 0;
	config.groundSnap = 0;
	const auto result = Motor::step(collision.capture(), actor(-5, 0, 0), config, {{100, 0, 20}, false}, {}, 0.1);
	ASSERT_EQ(result.status, Motor::Status::Complete);
	EXPECT_TRUE(result.blocked);
	EXPECT_NEAR(result.displacement.x, 4.69, 0.001);
	EXPECT_NEAR(result.displacement.z, 2.0, 0.001);
}

TEST(CharacterMotorTest, InitialPenetrationAndInvalidPoseAreNotCommitted)
{
	spk::EngineHeadless engine;
	spk::Entity3D obstacle("Obstacle");
	engine.addEntity(&obstacle);
	obstacle.addComponent<spk::BoxCollider>().setHalfExtents({4, 4, 4});
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto view = collision.capture();
	const auto result = Motor::step(view, actor(0, 0, 0), {}, {{10, 0, 0}, false}, {}, 0.1);
	EXPECT_EQ(result.status, Motor::Status::InitialOverlap);
	EXPECT_EQ(result.displacement, spk::Geometry::Vector{});
	EXPECT_EQ(Motor::validatePose(view, actor(10, 0, 0)), Motor::Status::Complete);
	EXPECT_EQ(Motor::step(view, actor(10, 0, 0), {}, {}, {}, -1).status, Motor::Status::InvalidInput);
}
