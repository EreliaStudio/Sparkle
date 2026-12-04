#include <gtest/gtest.h>

#include <chrono>
#include <memory>

#include "collision/sphere_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_constants.hpp"
#include "engine/physics_system3d.hpp"

namespace
{
	using namespace spk;

	void step(EngineHeadless &engine)
	{
		const auto delta = std::chrono::milliseconds(16);
		UpdateContext context{delta, delta};
		engine.updateState(context);
	}

	SphereCollider &sphere(EngineHeadless &engine, Entity3D &entity, Vector3 position, bool movable = false)
	{
		entity.transform().place(position);
		auto &collider = entity.addComponent<SphereCollider>();
		collider.setRadius(0.5f);
		if (movable)
		{
			entity.addComponent<PhysicsComponent3D>();
		}
		engine.addEntity(&entity);
		return collider;
	}

	TEST(PenetrationIntegrationTest, StationaryPhysicalBodiesShareOneCorrection)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D a("first"), b("second");
		auto &ca = sphere(engine, a, {-0.3f, 0, 0}, true);
		auto &cb = sphere(engine, b, {0.3f, 0, 0}, true);
		ASSERT_EQ(ca.penetrationCount(), 1u);
		ASSERT_EQ(cb.penetrationCount(), 1u);
		step(engine);
		EXPECT_NEAR(a.transform().position().x, -0.5f, 1e-4f);
		EXPECT_NEAR(b.transform().position().x, 0.5f, 1e-4f);
		EXPECT_EQ(ca.penetrationCount(), 0u);
		EXPECT_EQ(cb.penetrationCount(), 0u);
		EXPECT_EQ(system.statistics().activeBodies, 0u);
		EXPECT_EQ(system.statistics().initialPenetrationPairs, 1u);
		EXPECT_EQ(system.statistics().penetrationIterations, 1u);
		EXPECT_EQ(system.statistics().penetrationPairVisits, 1u);
		EXPECT_EQ(system.statistics().penetrationCorrections, 1u);
		EXPECT_EQ(system.statistics().penetrationPairs, 0u);
		step(engine);
		EXPECT_EQ(system.statistics().penetrationIterations, 0u);
	}

	TEST(PenetrationIntegrationTest, SeedsExistingOverlapWhenSystemIsAdded)
	{
		EngineHeadless engine;
		Entity3D a("physical"), b("static");
		auto &ca = sphere(engine, a, {-0.75f, 0, 0}, true);
		sphere(engine, b, {});
		ASSERT_EQ(ca.penetrationCount(), 1u);
		auto &system = engine.addSystem<PhysicsSystem3D>();
		step(engine);
		EXPECT_NEAR(a.transform().position().x, -1, 1e-4f);
		EXPECT_EQ(b.transform().position(), Vector3{});
		EXPECT_EQ(system.statistics().penetrationPairs, 0u);
	}

	TEST(PenetrationIntegrationTest, StaticPairRemainsUnchanged)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D a("static a"), b("static b");
		sphere(engine, a, {-0.3f, 0, 0});
		sphere(engine, b, {0.3f, 0, 0});
		step(engine);
		EXPECT_EQ(a.transform().position(), Vector3(-0.3f, 0, 0));
		EXPECT_EQ(b.transform().position(), Vector3(0.3f, 0, 0));
		EXPECT_EQ(system.statistics().penetrationCorrections, 0u);
		EXPECT_EQ(system.statistics().penetrationPairs, 1u);
		EXPECT_EQ(system.statistics().penetrationIterations, 1u);
	}

	TEST(PenetrationIntegrationTest, UsesLatestDepthWithoutAnotherEntry)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D a("physical"), b("static");
		auto &ca = sphere(engine, a, {-0.9f, 0, 0}, true);
		sphere(engine, b, {});
		ASSERT_EQ(ca.penetrationCount(), 1u);
		int entries = 0;
		auto contract = ca.OnPenetration().subscribe(Collision::Status::Entry, [&](const CollisionHit &) {
			++entries;
		});
		a.transform().place({-0.2f, 0, 0});
		EXPECT_EQ(entries, 0);
		step(engine);
		EXPECT_NEAR(a.transform().position().x, -1, 1e-4f);
		EXPECT_EQ(system.statistics().penetrationCorrections, 1u);
	}

	TEST(PenetrationIntegrationTest, ResolvesNewPairsCreatedByCorrection)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D a("static"), b("first physical"), c("second physical");
		sphere(engine, a, {});
		auto &cb = sphere(engine, b, {0.6f, 0, 0}, true);
		auto &cc = sphere(engine, c, {1.7f, 0, 0}, true);
		ASSERT_EQ(cb.penetrationCount(), 1u);
		ASSERT_EQ(cc.penetrationCount(), 0u);
		step(engine);
		EXPECT_NEAR(b.transform().position().x, 1, 2e-4f);
		EXPECT_NEAR(c.transform().position().x, 2, 2e-4f);
		EXPECT_EQ(cb.penetrationCount(), 0u);
		EXPECT_EQ(cc.penetrationCount(), 0u);
		EXPECT_GT(system.statistics().penetrationCorrections, 1u);
		EXPECT_LE(system.statistics().penetrationIterations, 3u);
		EXPECT_EQ(system.statistics().penetrationSupportAccelerations, 1u);
	}

	TEST(PenetrationIntegrationTest, SupportedPairDoesNotSkipAnObstructingCollider)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D a("static"), b("supported"), c("moving"), d("obstacle");
		sphere(engine, a, {});
		sphere(engine, b, {1, 0, 0}, true);
		sphere(engine, c, {1.7f, 0, 0}, true);
		sphere(engine, d, {2.75f, 0, 0});
		step(engine);
		EXPECT_EQ(system.statistics().penetrationSupportAccelerations, 0u);
		EXPECT_GT(system.statistics().penetrationPairs, 0u);
		EXPECT_LE(system.statistics().penetrationIterations, Physics::Constants::MaxPenetrationIterations);
	}

	TEST(PenetrationIntegrationTest, ImpossibleConstraintsAreBounded)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D a("left"), b("physical"), c("right");
		sphere(engine, a, {-0.75f, 0, 0});
		sphere(engine, b, {}, true);
		sphere(engine, c, {0.75f, 0, 0});
		step(engine);
		EXPECT_LE(system.statistics().penetrationIterations, 5u);
		EXPECT_EQ(system.statistics().penetrationCyclePeriod, 2u);
		EXPECT_GT(system.statistics().penetrationPairs, 0u);
		const auto position = b.transform().position();
		step(engine);
		EXPECT_EQ(b.transform().position(), position);
		EXPECT_GT(system.statistics().penetrationPairs, 0u);
	}

	TEST(PenetrationIntegrationTest, DestroyedAndTransferredColliderLeavesNoStalePair)
	{
		EngineHeadless first, second;
		auto &system = first.addSystem<PhysicsSystem3D>();
		auto &otherSystem = second.addSystem<PhysicsSystem3D>();
		Entity3D body("physical");
		auto &ca = sphere(first, body, {}, true);
		auto obstacle = std::make_unique<Entity3D>("temporary obstacle");
		sphere(first, *obstacle, {0.6f, 0, 0});
		ASSERT_EQ(ca.penetrationCount(), 1u);
		obstacle.reset();
		step(first);
		EXPECT_EQ(system.statistics().penetrationPairs, 0u);
		EXPECT_EQ(body.transform().position(), Vector3{});
		obstacle = std::make_unique<Entity3D>("transferred obstacle");
		sphere(first, *obstacle, {0.6f, 0, 0});
		ASSERT_EQ(ca.penetrationCount(), 1u);
		first.removeEntity(obstacle.get());
		second.addEntity(obstacle.get());
		step(first);
		step(second);
		EXPECT_EQ(system.statistics().penetrationPairs, 0u);
		EXPECT_EQ(otherSystem.statistics().penetrationPairs, 0u);
		EXPECT_EQ(body.transform().position(), Vector3{});
	}

	TEST(PenetrationIntegrationTest, RemovingAndReaddingSystemReseedsPairs)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D a("physical"), b("static");
		auto &ca = sphere(engine, a, {-0.6f, 0, 0}, true);
		sphere(engine, b, {});
		engine.removeSystem(system);
		step(engine);
		EXPECT_EQ(ca.penetrationCount(), 1u);
		auto &next = engine.addSystem<PhysicsSystem3D>();
		step(engine);
		EXPECT_EQ(ca.penetrationCount(), 0u);
		EXPECT_EQ(next.statistics().penetrationCorrections, 1u);
	}

	TEST(PenetrationIntegrationTest, PassiveChildCorrectsParentAndPreservesIndependentChild)
	{
		EngineHeadless engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D parent("physical parent"), child("passive child", &parent), independent("physical child", &parent), wall("wall");
		parent.addComponent<PhysicsComponent3D>();
		child.transform().place({1, 0, 0});
		auto &collider = child.addComponent<SphereCollider>();
		collider.setRadius(0.5f);
		independent.transform().place({0, 3, 0});
		independent.addComponent<PhysicsComponent3D>();
		engine.addEntity(&parent);
		sphere(engine, wall, {1.6f, 0, 0});
		ASSERT_EQ(collider.penetrationCount(), 1u);
		step(engine);
		EXPECT_NEAR(parent.transform().position().x, -0.4f, 1e-4f);
		EXPECT_EQ(child.transform().position(), Vector3(1, 0, 0));
		EXPECT_EQ(independent.transform().position(ReferenceFrame::World), Vector3(0, 3, 0));
		EXPECT_EQ(collider.penetrationCount(), 0u);
	}

	TEST(PenetrationIntegrationTest, ShapesOfSameBodyAreNotSeparated)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D parent("physical parent"), a("first shape", &parent), b("second shape", &parent);
		parent.addComponent<PhysicsComponent3D>();
		a.transform().place({-0.3f, 0, 0});
		b.transform().place({0.3f, 0, 0});
		a.addComponent<SphereCollider>().setRadius(0.5f);
		b.addComponent<SphereCollider>().setRadius(0.5f);
		engine.addEntity(&parent);
		step(engine);
		EXPECT_EQ(parent.transform().position(), Vector3{});
		EXPECT_EQ(a.transform().position(), Vector3(-0.3f, 0, 0));
		EXPECT_EQ(b.transform().position(), Vector3(0.3f, 0, 0));
		EXPECT_EQ(system.statistics().penetrationCorrections, 0u);
	}
}
