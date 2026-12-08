#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "collision/mesh_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_system3d.hpp"
#include "engine/trigger_system3d.hpp"
#include "geometry/primitive_mesh.hpp"

namespace
{
	using namespace spk;

	void step(EngineHeadless &engine)
	{
		UpdateContext context{std::chrono::seconds(1), std::chrono::seconds(1)};
		engine.updateState(context);
	}

	MeshCollider &box(Entity3D &entity, Vector3 size, Collider::GroupMask mask = {})
	{
		auto &collider = entity.addComponent<MeshCollider>();
		collider.bind(Geometry::Primitives::box({}, size));
		collider.setGroupMask(mask);
		return collider;
	}

	TriggerComponent3D &zone(Entity3D &entity, Vector3 size = {4, 4, 4})
	{
		box(entity, size, TriggerComponent3D::TriggerMask);
		return entity.addComponent<TriggerComponent3D>();
	}
}

TEST(TriggerSystemTest, ClosedZoneDetectsContainedSurfaceAndDeduplicatesEntity)
{
	EngineHeadless engine;
	engine.addSystem<TriggerSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor);
	box(player, {1, 1, 1});
	box(player, {0.5f, 0.5f, 0.5f});
	player.transform().place({5, 0, 0});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	std::vector<std::string> events;
	auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &hit) {
		EXPECT_EQ(hit.entity(), &player);
		events.push_back("entry");
	});
	auto stay = trigger.OnStay().subscribe([&](const TriggerHit &hit) {
		EXPECT_EQ(hit.entity(), &player);
		events.push_back("stay");
	});
	auto exit = trigger.OnExit().subscribe([&](const TriggerHit &hit) {
		EXPECT_EQ(hit.entity(), &player);
		events.push_back("exit");
	});
	step(engine);
	EXPECT_TRUE(events.empty());
	player.transform().place({});
	step(engine);
	EXPECT_EQ(events, (std::vector<std::string>{"entry"}));
	step(engine);
	EXPECT_EQ(events, (std::vector<std::string>{"entry", "stay"}));
	player.removeComponent(*player.getComponent<MeshCollider>());
	step(engine);
	EXPECT_EQ(events, (std::vector<std::string>{"entry", "stay", "stay"}));
	player.transform().place({5, 0, 0});
	step(engine);
	EXPECT_EQ(events, (std::vector<std::string>{"entry", "stay", "stay", "exit"}));
}

TEST(TriggerSystemTest, LayerTagAndGroupFiltersMatchOneColliderAndFollowLiveEdits)
{
	EngineHeadless engine;
	engine.addSystem<TriggerSystem3D>();
	Entity3D sensor("zone"), player("player"), npc("npc");
	auto &trigger = zone(sensor);
	const auto targetGroup = NamedMaskRegistry::groups().registerName("trigger-test-target");
	const auto unrelated = NamedMaskRegistry::groups().registerName("trigger-test-unrelated");
	player.setLayers({"trigger-test-layer"});
	player.setTags({"trigger-test-player"});
	npc.setLayers({"trigger-test-layer"});
	npc.setTags({"trigger-test-npc"});
	auto &matching = box(player, {1, 1, 1}, targetGroup);
	box(player, {1, 1, 1}, unrelated);
	box(npc, {1, 1, 1}, targetGroup);
	trigger.setFilter({.layers = player.layerMask(), .tags = player.tagMask(), .groups = targetGroup});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	engine.addEntity(&npc);
	int entries = 0, exits = 0;
	auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &hit) {
		EXPECT_EQ(hit.entity(), &player);
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const TriggerHit &hit) {
		EXPECT_EQ(hit.entity(), &player);
		++exits;
	});
	step(engine);
	EXPECT_EQ(entries, 1);
	matching.setGroupMask(unrelated);
	step(engine);
	EXPECT_EQ(exits, 1);
	matching.setGroupMask(targetGroup);
	step(engine);
	EXPECT_EQ(entries, 2);
	player.removeTag("trigger-test-player");
	step(engine);
	EXPECT_EQ(exits, 2);
	player.addTag("trigger-test-player");
	player.removeLayer("trigger-test-layer");
	step(engine);
	EXPECT_EQ(entries, 2);
	player.addLayer("trigger-test-layer");
	step(engine);
	EXPECT_EQ(entries, 3);
	trigger.setFilter({.groups = Collider::GroupMask{}});
	step(engine);
	EXPECT_EQ(exits, 3);
}

TEST(TriggerSystemTest, FastTraversalEmitsEntryThenExitWithoutBlocking)
{
	EngineHeadless engine;
	auto &system = engine.addSystem<TriggerSystem3D>();
	// Registration order must not affect post-physics trigger evaluation.
	engine.addSystem<PhysicsSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor, {1, 3, 3});
	box(player, {0.5f, 0.5f, 0.5f}, PhysicsComponent3D::PhysicsMask);
	player.transform().place({-5, 0, 0});
	auto &physics = player.addComponent<PhysicsComponent3D>();
	physics.setVelocity({10, 0, 0});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	std::vector<std::string> events;
	auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &) {
		events.push_back("entry");
	});
	auto exit = trigger.OnExit().subscribe([&](const TriggerHit &) {
		events.push_back("exit");
	});
	step(engine);
	EXPECT_EQ(events, (std::vector<std::string>{"entry", "exit"}));
	EXPECT_EQ(player.transform().position(), Vector3(5, 0, 0));
	EXPECT_EQ(physics.velocity(), Vector3(10, 0, 0));
	EXPECT_GT(system.statistics().sweepCandidates, 0u);
	EXPECT_EQ(system.statistics().unresolvedSweeps, 0u);
	step(engine);
	EXPECT_EQ(events.size(), 2u);
}

TEST(TriggerSystemTest, MovingZoneUsesRelativeTranslation)
{
	EngineHeadless engine;
	engine.addSystem<PhysicsSystem3D>();
	engine.addSystem<TriggerSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor, {1, 3, 3});
	box(player, {0.5f, 0.5f, 0.5f});
	sensor.transform().place({-5, 0, 0});
	sensor.addComponent<PhysicsComponent3D>().setVelocity({10, 0, 0});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	int entries = 0, exits = 0;
	auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &hit) {
		EXPECT_EQ(hit.entity(), &player);
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const TriggerHit &) {
		++exits;
	});
	step(engine);
	EXPECT_EQ(entries, 1);
	EXPECT_EQ(exits, 1);
	EXPECT_EQ(sensor.transform().position(), Vector3(5, 0, 0));
}

TEST(TriggerSystemTest, ConcaveOrDisconnectedZoneRejectsBoundsOnlyOverlap)
{
	EngineHeadless engine;
	engine.addSystem<TriggerSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = sensor.addComponent<TriggerComponent3D>();
	auto &left = sensor.addComponent<MeshCollider>();
	left.bind(Geometry::Primitives::box({-3, 0, 0}, {2, 2, 2}));
	left.setGroupMask(TriggerComponent3D::TriggerMask);
	auto &right = sensor.addComponent<MeshCollider>();
	right.bind(Geometry::Primitives::box({3, 0, 0}, {2, 2, 2}));
	right.setGroupMask(TriggerComponent3D::TriggerMask);
	box(player, {1, 1, 1});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	int entries = 0;
	auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &) {
		++entries;
	});
	step(engine);
	EXPECT_EQ(entries, 0);
	player.transform().place({3, 0, 0});
	step(engine);
	EXPECT_EQ(entries, 1);
}

TEST(TriggerSystemTest, DestructionAndDeactivationProduceSafeExit)
{
	EngineHeadless engine;
	engine.addSystem<TriggerSystem3D>();
	Entity3D sensor("zone");
	auto &trigger = zone(sensor);
	auto player = std::make_unique<Entity3D>("player");
	box(*player, {1, 1, 1});
	engine.addEntity(&sensor);
	engine.addEntity(player.get());
	int entries = 0, exits = 0;
	std::uint64_t id = 0;
	auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &hit) {
		id = hit.entityId();
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const TriggerHit &hit) {
		EXPECT_EQ(hit.entityId(), id);
		if (!player)
		{
			EXPECT_EQ(hit.entity(), nullptr);
		}
		++exits;
	});
	step(engine);
	EXPECT_EQ(entries, 1);
	sensor.deactivate();
	step(engine);
	EXPECT_EQ(exits, 1);
	sensor.activate();
	step(engine);
	EXPECT_EQ(entries, 2);
	player.reset();
	step(engine);
	EXPECT_EQ(exits, 2);
	step(engine);
	EXPECT_EQ(exits, 2);
}

TEST(TriggerSystemTest, PlayerOpensWallButNonPlayerStops)
{
	for (const bool isPlayer : {false, true})
	{
		SCOPED_TRACE(isPlayer);
		EngineHeadless engine;
		engine.addSystem<PhysicsSystem3D>();
		engine.addSystem<TriggerSystem3D>();
		Entity3D sensor("zone"), wall("wall"), actor("actor");
		auto &trigger = zone(sensor, {2, 3, 3});
		sensor.transform().place({-2, 0, 0});
		box(wall, {0.5f, 3, 2}, PhysicsComponent3D::PhysicsMask);
		wall.transform().place({2, 0, 0});
		box(actor, {1, 1, 1}, PhysicsComponent3D::PhysicsMask);
		actor.transform().place({-4, 0, 0});
		const auto playerTag = NamedMaskRegistry::tags().registerName("trigger-test-player");
		if (isPlayer)
		{
			actor.addTag("trigger-test-player");
		}
		trigger.setFilter({.tags = playerTag, .groups = PhysicsComponent3D::PhysicsMask});
		auto &physics = actor.addComponent<PhysicsComponent3D>();
		physics.setVelocity({2, 0, 0});
		engine.addEntity(&sensor);
		engine.addEntity(&wall);
		engine.addEntity(&actor);
		int entries = 0;
		auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &hit) {
			EXPECT_EQ(hit.entity(), &actor);
			++entries;
			wall.transform().place({2, 4, 0});
		});
		step(engine);
		EXPECT_EQ(actor.transform().position(), Vector3(-2, 0, 0));
		EXPECT_EQ(entries, isPlayer ? 1 : 0);
		step(engine);
		step(engine);
		EXPECT_NEAR(actor.transform().position().x, isPlayer ? 2 : 1.25, 1e-4);
		EXPECT_EQ(wall.transform().position().y, isPlayer ? 4 : 0);
		EXPECT_EQ(physics.velocity(), isPlayer ? Vector3(2, 0, 0) : Vector3{});
	}
}

TEST(TriggerSystemTest, SharedFrameReusesGeometryAndInvalidatesAfterMovement)
{
	EngineHeadless engine;
	auto &physics = engine.addSystem<PhysicsSystem3D>();
	auto &triggers = engine.addSystem<TriggerSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor);
	box(player, {1, 1, 1}, PhysicsComponent3D::PhysicsMask);
	auto &body = player.addComponent<PhysicsComponent3D>();
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	int entries = 0, exits = 0;
	auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &) {
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const TriggerHit &) {
		++exits;
	});
	step(engine);
	EXPECT_EQ(entries, 1);
	const auto first = triggers.sharedStatistics();
	EXPECT_GT(first.shapeCacheHits, 0u);
	EXPECT_GT(first.bvhCacheHits, 0u);
	body.setVelocity({8, 0, 0});
	step(engine);
	EXPECT_EQ(exits, 1);
	EXPECT_GT(physics.sharedStatistics().crossSystemShapeHits, 0u);
	EXPECT_GT(triggers.sharedStatistics().bvhTraversals, 0u);
}
