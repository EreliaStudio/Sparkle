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
	floor.addBehaviour<spk::BoxCollider>().setHalfExtents({10, 0.5f, 10});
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
	wall.addBehaviour<spk::BoxCollider>().setHalfExtents({0.01f, 5, 50});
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
	obstacle.addBehaviour<spk::BoxCollider>().setHalfExtents({4, 4, 4});
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto view = collision.capture();
	const auto result = Motor::step(view, actor(0, 0, 0), {}, {{10, 0, 0}, false}, {}, 0.1);
	EXPECT_EQ(result.status, Motor::Status::InitialOverlap);
	EXPECT_EQ(result.displacement, spk::Geometry::Vector{});
	EXPECT_EQ(Motor::validatePose(view, actor(10, 0, 0)), Motor::Status::Complete);
	EXPECT_EQ(Motor::step(view, actor(10, 0, 0), {}, {}, {}, -1).status, Motor::Status::InvalidInput);
}

TEST(CharacterMotorTest, LowStepAndCeilingAreValidatedByContinuousCasts)
{
	spk::EngineHeadless engine;
	spk::Entity3D floor("Floor");
	spk::Entity3D stair("Step");
	spk::Entity3D ceiling("Ceiling");
	engine.addEntity(&floor);
	engine.addEntity(&stair);
	engine.addEntity(&ceiling);
	floor.transform().place({0, -0.5f, 0});
	floor.addBehaviour<spk::BoxCollider>().setHalfExtents({10, 0.5f, 10});
	stair.transform().place({1, 0.1f, 0});
	stair.addBehaviour<spk::BoxCollider>().setHalfExtents({0.5f, 0.1f, 2});
	ceiling.transform().place({-3, 2.2f, 0});
	ceiling.addBehaviour<spk::BoxCollider>().setHalfExtents({1, 0.1f, 2});
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto view = collision.capture();
	Motor::Config config;
	config.gravity = 0;
	const auto step = Motor::step(view, actor(-0.5, 0.0001, 0), config, {{1.5, 0, 0}, false}, {0, true}, 1.0);
	ASSERT_EQ(step.status, Motor::Status::Complete);
	EXPECT_TRUE(step.stepped);
	EXPECT_TRUE(step.state.grounded);
	EXPECT_NEAR(step.displacement.x, 1.5, 1e-6);
	EXPECT_NEAR(step.displacement.y, 0.2, 0.001);

	const auto jump = Motor::step(view, actor(-3, 0.0001, 0), config, {{}, true}, {0, true}, 0.2);
	ASSERT_EQ(jump.status, Motor::Status::Complete);
	EXPECT_NEAR(jump.displacement.y, 0.2999, 0.001);
	EXPECT_EQ(jump.state.verticalVelocity, 0.0);
	EXPECT_FALSE(jump.state.grounded);
}

TEST(CharacterMotorTest, ShallowConvexPenetrationHasBoundedRecovery)
{
	spk::EngineHeadless engine;
	spk::Entity3D floor("Floor");
	engine.addEntity(&floor);
	floor.transform().place({0, -0.5f, 0});
	floor.addBehaviour<spk::BoxCollider>().setHalfExtents({5, 0.5f, 5});
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto view = collision.capture();
	const auto result = Motor::step(view, actor(0, -0.02, 0), {}, {}, {}, 1.0 / 60.0);
	ASSERT_EQ(result.status, Motor::Status::Complete);
	EXPECT_TRUE(result.recovered);
	EXPECT_NEAR(result.displacement.y, 0.0201, 1e-6);
	EXPECT_EQ(Motor::validatePose(view, actor(0, -0.02 + result.displacement.y, 0)), Motor::Status::Complete);
}
