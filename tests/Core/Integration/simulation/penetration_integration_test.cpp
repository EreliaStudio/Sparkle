#include <gtest/gtest.h>

#include "geometry/primitive_mesh.hpp"
#include "runtime/update_context.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/collision/spatial_query_services.hpp"
#include "simulation/physics/physics_component3d.hpp"
#include "simulation/physics/physics_system3d.hpp"
#include "simulation/services.hpp"
#include "simulation/simulation.hpp"

TEST(PenetrationIntegrationTest, SeparatesCrossingSurfacesAndKeepsRestingContact)
{
	spk::Simulation engine;
	spk::Entity3D first("first"), second("second");
	auto &a = first.addComponent<spk::MeshCollider>();
	auto &b = second.addComponent<spk::MeshCollider>();
	a.setGroupMask(spk::PhysicsComponent3D::PhysicsMask);
	b.setGroupMask(spk::PhysicsComponent3D::PhysicsMask);
	a.bind(spk::Geometry::Primitives::cube({}, 1));
	b.bind(spk::Geometry::Primitives::cube({}, 1));
	first.addComponent<spk::PhysicsComponent3D>();
	second.addComponent<spk::PhysicsComponent3D>();
	second.transform().place({0.75f, 0, 0});
	engine.addEntity(&first);
	engine.addEntity(&second);
	auto &physics = engine.addSystem<spk::PhysicsSystem3D>();
	EXPECT_TRUE(spk::services(&engine)->intersection->intersects(a, b));
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);

	spk::UpdateContext tick{std::chrono::milliseconds(16), std::chrono::milliseconds(16)};
	engine.updateState(tick);
	EXPECT_NEAR(first.transform().position().x, -0.125, 1e-6);
	EXPECT_NEAR(second.transform().position().x, 0.875, 1e-6);
	EXPECT_EQ(physics.statistics().penetrationCorrections, 1u);
	EXPECT_EQ(physics.statistics().penetrationPairs, 0u);
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);

	engine.updateState(tick);
	EXPECT_EQ(physics.statistics().penetrationCorrections, 0u);
	EXPECT_NEAR(first.transform().position().x, -0.125, 1e-6);
	EXPECT_NEAR(second.transform().position().x, 0.875, 1e-6);
}

TEST(PenetrationIntegrationTest, RestingContactCanBecomeCrossingWithoutNewEntry)
{
	spk::Simulation engine;
	spk::Entity3D moving("moving"), fixed("fixed");
	auto &a = moving.addComponent<spk::MeshCollider>();
	auto &b = fixed.addComponent<spk::MeshCollider>();
	a.setGroupMask(spk::PhysicsComponent3D::PhysicsMask);
	b.setGroupMask(spk::PhysicsComponent3D::PhysicsMask);
	const auto mesh = spk::Geometry::Primitives::cube({}, 1);
	a.bind(mesh);
	b.bind(mesh);
	moving.addComponent<spk::PhysicsComponent3D>();
	moving.transform().place({-1, 0, 0});
	engine.addEntity(&moving);
	engine.addEntity(&fixed);
	auto &physics = engine.addSystem<spk::PhysicsSystem3D>();
	spk::UpdateContext tick{std::chrono::milliseconds(16), std::chrono::milliseconds(16)};
	ASSERT_EQ(a.contactCount(), 1u);
	engine.updateState(tick);
	EXPECT_EQ(physics.statistics().penetrationCorrections, 0u);
	int entries = 0, exits = 0;
	auto subscription = a.OnEntry().subscribe([&](const spk::CollisionHit &) {
		++entries;
	});
	auto exitSubscription = a.OnExit().subscribe([&](const spk::CollisionHit &) {
		++exits;
	});
	moving.transform().place({-0.75f, 0, 0});
	ASSERT_EQ(a.contactCount(), 1u);
	engine.updateState(tick);
	EXPECT_NEAR(moving.transform().position().x, -1, 1e-6);
	EXPECT_EQ(physics.statistics().penetrationCorrections, 1u);
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(entries, 0);
	EXPECT_EQ(exits, 0);
}
