#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "core/context/update_context.hpp"
#include "engine/collision/composite_collider.hpp"
#include "engine/collision/constants.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics/physics_component3d.hpp"
#include "engine/physics/physics_system3d.hpp"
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

	MeshCollider &zone(Entity3D &entity, Vector3 size = {4, 4, 4})
	{
		auto &collider = box(entity, size, PhysicsComponent3D::PhysicsMask);
		collider.setIsTrigger(true);
		return collider;
	}
}

TEST(ColliderTriggerTest, ContactAndContainmentAreOneContinuousPresence)
{
	EngineHeadless engine;
	engine.addSystem<PhysicsSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor);
	auto &target = box(player, {1, 1, 1});
	EXPECT_FALSE(target.isTrigger());
	player.transform().place({5, 0, 0});
	std::vector<std::string> events;
	auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &hit) {
		EXPECT_EQ(hit.other.collider, &target);
		events.push_back("entry");
	});
	auto exit = trigger.OnExit().subscribe([&](const CollisionHit &) {
		events.push_back("exit");
	});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	EXPECT_TRUE(events.empty());
	player.transform().place({2.25f, 0, 0});
	EXPECT_EQ(events, (std::vector<std::string>{"entry"}));
	player.transform().place({});
	step(engine);
	EXPECT_EQ(events, (std::vector<std::string>{"entry"}));
	player.transform().place({-2.25f, 0, 0});
	EXPECT_EQ(events, (std::vector<std::string>{"entry"}));
	player.transform().place({-5, 0, 0});
	EXPECT_EQ(events, (std::vector<std::string>{"entry", "exit"}));
}

TEST(ColliderTriggerTest, RestingClearanceDoesNotEnterTriggerVolume)
{
	EngineHeadless engine;
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor, {1, 1, 1});
	auto &target = box(player, {1, 1, 1});
	constexpr float tolerance = Collision::Constants::ContactTolerance;
	player.transform().place({1 + tolerance / 2, 0, 0});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	int entries = 0, exits = 0;
	auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &) {
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const CollisionHit &) {
		++exits;
	});
	EXPECT_EQ(trigger.contactCount(), 0u);
	EXPECT_EQ(target.contactCount(), 0u);
	player.transform().place({1 - tolerance / 2, 0, 0});
	EXPECT_EQ(entries, 1);
	EXPECT_EQ(trigger.contactCount(), 1u);
	player.transform().place({1 + tolerance / 2, 0, 0});
	EXPECT_EQ(exits, 1);
	EXPECT_EQ(trigger.contactCount(), 0u);
	EXPECT_EQ(target.contactCount(), 0u);
}

TEST(ColliderTriggerTest, LayerTagAndGroupFiltersFollowLiveEdits)
{
	EngineHeadless engine;
	engine.addSystem<PhysicsSystem3D>();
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
	trigger.setContactFilter({.layers = player.layerMask(), .tags = player.tagMask(), .groups = targetGroup});
	int entries = 0, exits = 0;
	auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &hit) {
		EXPECT_EQ(hit.other.collider, &matching);
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const CollisionHit &) {
		++exits;
	});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	engine.addEntity(&npc);
	EXPECT_EQ(entries, 1);
	matching.setGroupMask(unrelated);
	EXPECT_EQ(exits, 1);
	matching.setGroupMask(targetGroup);
	EXPECT_EQ(entries, 2);
	player.removeTag("trigger-test-player");
	EXPECT_EQ(exits, 2);
	player.removeLayer("trigger-test-layer");
	player.addTag("trigger-test-player");
	EXPECT_EQ(entries, 2);
	player.addLayer("trigger-test-layer");
	EXPECT_EQ(entries, 3);
	trigger.setContactFilter({.groups = Collider::GroupMask{}});
	EXPECT_EQ(exits, 3);
}

TEST(ColliderTriggerTest, FastTraversalEmitsEntryThenExitWithoutBlocking)
{
	EngineHeadless engine;
	engine.addSystem<PhysicsSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor, {1, 3, 3});
	box(player, {0.5f, 0.5f, 0.5f}, PhysicsComponent3D::PhysicsMask);
	player.transform().place({-5, 0, 0});
	auto &physics = player.addComponent<PhysicsComponent3D>();
	physics.setVelocity({10, 0, 0});
	std::vector<std::string> events;
	auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &) {
		events.push_back("entry");
	});
	auto exit = trigger.OnExit().subscribe([&](const CollisionHit &) {
		events.push_back("exit");
	});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	step(engine);
	EXPECT_EQ(events, (std::vector<std::string>{"entry", "exit"}));
	EXPECT_EQ(player.transform().position(), Vector3(5, 0, 0));
	EXPECT_EQ(physics.velocity(), Vector3(10, 0, 0));
	step(engine);
	EXPECT_EQ(events.size(), 2u);
}

TEST(ColliderTriggerTest, MovingTriggerUsesRelativeTranslation)
{
	EngineHeadless engine;
	engine.addSystem<PhysicsSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor, {1, 3, 3});
	auto &target = box(player, {0.5f, 0.5f, 0.5f});
	sensor.transform().place({-5, 0, 0});
	sensor.addComponent<PhysicsComponent3D>().setVelocity({10, 0, 0});
	int entries = 0, exits = 0;
	auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &hit) {
		EXPECT_EQ(hit.other.collider, &target);
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const CollisionHit &) {
		++exits;
	});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	step(engine);
	EXPECT_EQ(entries, 1);
	EXPECT_EQ(exits, 1);
	EXPECT_EQ(sensor.transform().position(), Vector3(5, 0, 0));
}

TEST(ColliderTriggerTest, DestructionAndDeactivationProduceSafeExit)
{
	EngineHeadless engine;
	engine.addSystem<PhysicsSystem3D>();
	Entity3D sensor("zone");
	auto &trigger = zone(sensor);
	auto player = std::make_unique<Entity3D>("player");
	box(*player, {1, 1, 1});
	int entries = 0, exits = 0;
	std::uint64_t id = 0;
	auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &hit) {
		id = hit.other.colliderId;
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const CollisionHit &hit) {
		EXPECT_EQ(hit.other.colliderId, id);
		++exits;
	});
	engine.addEntity(&sensor);
	engine.addEntity(player.get());
	EXPECT_EQ(entries, 1);
	sensor.deactivate();
	EXPECT_EQ(exits, 1);
	sensor.activate();
	EXPECT_EQ(entries, 2);
	player.reset();
	EXPECT_EQ(exits, 2);
	step(engine);
	EXPECT_EQ(exits, 2);
}

TEST(ColliderTriggerTest, PlayerOpensWallButNonPlayerStops)
{
	for (const bool isPlayer : {false, true})
	{
		SCOPED_TRACE(isPlayer);
		EngineHeadless engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D sensor("zone"), wall("wall"), actor("actor");
		auto &trigger = zone(sensor, {2, 3, 3});
		sensor.transform().place({-2, 0, 0});
		box(wall, {0.5f, 3, 2}, PhysicsComponent3D::PhysicsMask);
		wall.transform().place({2, 0, 0});
		auto &target = box(actor, {1, 1, 1}, PhysicsComponent3D::PhysicsMask);
		actor.transform().place({-4, 0, 0});
		const auto playerTag = NamedMaskRegistry::tags().registerName("trigger-test-player");
		if (isPlayer)
		{
			actor.addTag("trigger-test-player");
		}
		trigger.setContactFilter({.tags = playerTag, .groups = PhysicsComponent3D::PhysicsMask});
		auto &physics = actor.addComponent<PhysicsComponent3D>();
		physics.setVelocity({2, 0, 0});
		int entries = 0;
		auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &hit) {
			EXPECT_EQ(hit.other.collider, &target);
			++entries;
			wall.transform().place({2, 4, 0});
		});
		engine.addEntity(&sensor);
		engine.addEntity(&wall);
		engine.addEntity(&actor);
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

TEST(ColliderTriggerTest, ToggleBlockingWithoutChangingContactAPI)
{
	for (const bool traversable : {false, true})
	{
		SCOPED_TRACE(traversable);
		EngineHeadless engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D wall("wall"), actor("actor");
		auto &boundary = box(wall, {1, 3, 3}, PhysicsComponent3D::PhysicsMask);
		boundary.setIsTrigger(traversable);
		auto &target = box(actor, {1, 1, 1}, PhysicsComponent3D::PhysicsMask);
		actor.transform().place({-3, 0, 0});
		actor.addComponent<PhysicsComponent3D>().setVelocity({6, 0, 0});
		int entries = 0, exits = 0;
		auto entry = boundary.OnEntry().subscribe([&](const CollisionHit &hit) {
			EXPECT_EQ(hit.other.collider, &target);
			++entries;
		});
		auto exit = boundary.OnExit().subscribe([&](const CollisionHit &) {
			++exits;
		});
		engine.addEntity(&wall);
		engine.addEntity(&actor);
		step(engine);
		EXPECT_NEAR(actor.transform().position().x, traversable ? 3 : -1, 1e-4);
		EXPECT_EQ(entries, 1);
		EXPECT_EQ(exits, traversable ? 1 : 0);
	}
}

TEST(ColliderTriggerTest, CompositeRemainsPresentUntilItsLastPartLeaves)
{
	EngineHeadless engine;
	engine.addSystem<PhysicsSystem3D>();
	Entity3D sensor("zone"), player("player");
	auto &trigger = zone(sensor);
	auto &target = player.addComponent<CompositeCollider>();
	const auto cube = Geometry::Primitives::cube({}, 1);
	const auto first = target.addMesh(cube, Matrix4x4::translation(-1, 0, 0));
	const auto second = target.addMesh(cube, Matrix4x4::translation(1, 0, 0));
	int entries = 0, exits = 0;
	auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &hit) {
		EXPECT_EQ(hit.other.collider, &target);
		++entries;
	});
	auto exit = trigger.OnExit().subscribe([&](const CollisionHit &) {
		++exits;
	});
	engine.addEntity(&sensor);
	engine.addEntity(&player);
	EXPECT_EQ(entries, 1);
	EXPECT_EQ(trigger.contactCount(), 2u);
	target.removeMesh(first);
	EXPECT_EQ(exits, 0);
	EXPECT_EQ(trigger.contactCount(), 1u);
	target.removeMesh(second);
	EXPECT_EQ(exits, 1);
	EXPECT_EQ(trigger.contactCount(), 0u);
}
