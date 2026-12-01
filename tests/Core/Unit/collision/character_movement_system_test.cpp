#include <gtest/gtest.h>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"
#include "motion/character_movement_system.hpp"

TEST(CharacterMovementSystemTest, FixedTicksGroundMoveJumpAndRejectInvalidTeleport)
{
	spk::EngineHeadless engine;
	spk::Entity3D floor("Floor");
	spk::Entity3D player("Player");
	engine.addEntity(&floor);
	engine.addEntity(&player);
	floor.transform().place({0, -0.5f, 0});
	floor.addComponent<spk::BoxCollider>().setHalfExtents({20, 0.5f, 20});
	player.transform().place({0, 3, 0});
	(void)player.addComponent<spk::CapsuleCollider>();
	auto &controller = player.addComponent<spk::CharacterController>();
	(void)engine.addSystem<spk::CollisionSystem>();
	auto &movement = engine.addSystem<spk::CharacterMovementSystem>();
	for (int tick = 0; tick < 120; ++tick)
	{
		movement.tick();
		ASSERT_EQ(controller.lastResult().status, spk::CharacterMotor::Status::Complete);
	}
	EXPECT_TRUE(controller.state().grounded);
	EXPECT_NEAR(player.transform().position().y, 0.9001, 0.001);
	controller.setDesiredVelocity({2, 0, 0});
	movement.tick();
	EXPECT_NEAR(player.transform().position().x, 2.0 / 60.0, 1e-6);
	const auto previous = player.transform().position();
	controller.requestTeleport({0, -0.5f, 0});
	movement.tick();
	EXPECT_EQ(controller.lastResult().status, spk::CharacterMotor::Status::InitialOverlap);
	EXPECT_EQ(player.transform().position(), previous);
	controller.requestJump();
	movement.tick();
	EXPECT_GT(player.transform().position().y, previous.y);
	EXPECT_FALSE(controller.state().grounded);
}

TEST(CharacterMovementSystemTest, MissingColliderIsNotDereferenced)
{
	spk::EngineHeadless engine;
	spk::Entity3D player("Player");
	engine.addEntity(&player);
	auto &capsule = player.addComponent<spk::CapsuleCollider>();
	auto &controller = player.addComponent<spk::CharacterController>();
	(void)engine.addSystem<spk::CollisionSystem>();
	auto &movement = engine.addSystem<spk::CharacterMovementSystem>();
	player.removeComponent(capsule);
	movement.tick();
	EXPECT_EQ(controller.lastResult().status, spk::CharacterMotor::Status::InvalidInput);
}

TEST(CharacterMovementSystemTest, FollowsNavigationRouteAndStopsAtGoal)
{
	spk::EngineHeadless engine;
	spk::Entity3D floor("Floor");
	spk::Entity3D npc("NPC");
	engine.addEntity(&floor);
	engine.addEntity(&npc);
	floor.transform().place({0, -0.5f, 0});
	floor.addComponent<spk::BoxCollider>().setHalfExtents({20, 0.5f, 20});
	npc.transform().place({0, 0.9001f, 0});
	(void)npc.addComponent<spk::CapsuleCollider>();
	auto &controller = npc.addComponent<spk::CharacterController>();
	(void)engine.addSystem<spk::CollisionSystem>();
	auto &movement = engine.addSystem<spk::CharacterMovementSystem>();
	using Graph = spk::Navigation::WalkingGraph;
	using Status = spk::Navigation::RouteFollower::Status;
	Graph::Builder builder;
	const auto start = builder.addNode({{0, 0.0001, 0}, 1});
	const auto goal = builder.addNode({{1, 0.0001, 0}, 1});
	builder.addEdge(start, goal, 1.0);
	const auto graph = builder.build();
	controller.followRoute(graph, graph.route(start, goal));
	for (int tick = 0; tick < 120; ++tick)
	{
		movement.tick();
		ASSERT_EQ(controller.lastResult().status, spk::CharacterMotor::Status::Complete);
	}
	EXPECT_EQ(controller.navigationStatus(), Status::Arrived);
	EXPECT_NEAR(npc.transform().position().x, 1.0, 0.051);
	const auto position = npc.transform().position();
	movement.tick();
	EXPECT_EQ(npc.transform().position().x, position.x);

	controller.followRoute(graph, graph.route(start, goal));
	controller.setNavigationGraph(builder.build());
	movement.tick();
	EXPECT_EQ(controller.navigationStatus(), Status::StaleRoute);
	EXPECT_EQ(npc.transform().position().x, position.x);
	controller.setDesiredVelocity({-1, 0, 0});
	movement.tick();
	EXPECT_EQ(controller.navigationStatus(), Status::Idle);
	EXPECT_LT(npc.transform().position().x, position.x);
}
