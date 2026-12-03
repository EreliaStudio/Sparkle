#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <numbers>

#include "collision/box_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_system3d.hpp"
#include "engine/transform3d.hpp"

namespace
{
	using namespace spk;

	void step(EngineHeadless &engine)
	{
		UpdateContext context{std::chrono::seconds(1), std::chrono::seconds(1)};
		engine.updateState(context);
	}

	TEST(PhysicsMotionIntegrationTest, FreeTranslationAndRotation)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body");
		auto &physics = body.addComponent<PhysicsComponent3D>();
		engine.addEntity(&body);
		physics.setVelocity({2, -1, 3});
		physics.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		step(engine);
		EXPECT_EQ(body.transform().position(), Vector3(2, -1, 3));
		EXPECT_NEAR(body.transform().eulerRotation().z, 90, 1e-4);
		EXPECT_EQ(system.statistics().activeBodies, 1u);
		physics.setVelocity({});
		physics.setAngularVelocity({});
		step(engine);
		EXPECT_EQ(system.statistics().activeBodies, 0u);
		EXPECT_EQ(system.statistics().casts, 0u);
		EXPECT_EQ(body.transform().position(), Vector3(2, -1, 3));
	}

	TEST(PhysicsMotionIntegrationTest, StopsFastSphereAgainstStaticSphere)
	{
		EngineHeadless engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), wall("obstacle");
		body.addComponent<SphereCollider>().setRadius(0.5f);
		wall.addComponent<SphereCollider>().setRadius(0.5f);
		wall.transform().place({5, 0, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setVelocity({100, 0, 0});
		engine.addEntity(&body);
		engine.addEntity(&wall);
		step(engine);
		EXPECT_NEAR(body.transform().position().x, 4, 1e-4);
		EXPECT_NEAR(physics.velocity().length(), 0, 1e-5);
	}

	TEST(PhysicsMotionIntegrationTest, AngularSweepStopsAtAnalyticContact)
	{
		EngineHeadless engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D bar("bar"), obstacle("sphere");
		bar.addComponent<BoxCollider>().setSize({4, 0.2f, 0.2f});
		obstacle.addComponent<SphereCollider>().setRadius(0.25f);
		obstacle.transform().place({0, 1.5f, 0});
		auto &physics = bar.addComponent<PhysicsComponent3D>();
		physics.setAngularVelocity({0, 0, std::numbers::pi_v<float>});
		engine.addEntity(&bar);
		engine.addEntity(&obstacle);
		step(engine);
		EXPECT_NEAR(bar.transform().eulerRotation().z, std::acos(0.35 / 1.5) * 180 / std::numbers::pi, 1e-3);
		EXPECT_EQ(physics.angularVelocity(), Vector3{});
		EXPECT_EQ(bar.transform().position(), Vector3{});
	}

	TEST(PhysicsMotionIntegrationTest, OpposingDiagonalVelocitiesKeepTangent)
	{
		EngineHeadless engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D a("a"), b("b");
		a.addComponent<SphereCollider>().setRadius(0.5f);
		b.addComponent<SphereCollider>().setRadius(0.5f);
		a.transform().place({-2, 0, 0});
		b.transform().place({2, 0, 0});
		auto &pa = a.addComponent<PhysicsComponent3D>();
		auto &pb = b.addComponent<PhysicsComponent3D>();
		pa.setVelocity({3, 1, 0});
		pb.setVelocity({-3, 1, 0});
		engine.addEntity(&a);
		engine.addEntity(&b);
		step(engine);
		EXPECT_NEAR(a.transform().position().x, -0.5, 1e-4);
		EXPECT_NEAR(b.transform().position().x, 0.5, 1e-4);
		EXPECT_NEAR(a.transform().position().y, 1, 1e-4);
		EXPECT_NEAR(b.transform().position().y, 1, 1e-4);
		EXPECT_EQ(pa.velocity(), Vector3(0, 1, 0));
		EXPECT_EQ(pb.velocity(), Vector3(0, 1, 0));
	}

	TEST(PhysicsMotionIntegrationTest, TriggerDoesNotBlock)
	{
		EngineHeadless engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D a("body"), b("trigger");
		a.addComponent<SphereCollider>().setRadius(0.5f);
		b.addComponent<SphereCollider>().setRadius(0.5f);
		b.transform().place({2, 0, 0});
		b.addComponent<PhysicsComponent3D>().setTrigger(true);
		a.addComponent<PhysicsComponent3D>().setVelocity({5, 0, 0});
		engine.addEntity(&a);
		engine.addEntity(&b);
		step(engine);
		EXPECT_EQ(a.transform().position(), Vector3(5, 0, 0));
	}
}
