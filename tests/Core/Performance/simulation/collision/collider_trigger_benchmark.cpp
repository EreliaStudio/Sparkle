#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <vector>

#include "context/update_context.hpp"
#include "geometry/primitive_mesh.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/physics/physics_component3d.hpp"
#include "simulation/physics/physics_system3d.hpp"
#include "simulation/simulation.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;

	void measureTriggerFrame(int count)
	{
		Simulation engine;
		auto &physics = engine.addSystem<PhysicsSystem3D>();
		Entity3D sensor("zone");
		auto &trigger = sensor.addComponent<MeshCollider>();
		trigger.bind(Geometry::Primitives::box({}, {12, 4, 4.f * count + 4}));
		trigger.setIsTrigger(true);
		trigger.setContactFilter({.groups = PhysicsComponent3D::PhysicsMask});
		sensor.transform().place({0, 0, 2.f * (count - 1)});
		std::size_t entries = 0, exits = 0;
		auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &) {
			++entries;
		});
		auto exit = trigger.OnExit().subscribe([&](const CollisionHit &) {
			++exits;
		});
		engine.addEntity(&sensor);
		const auto mesh = Geometry::Primitives::box({}, {1, 1, 1});
		std::vector<std::unique_ptr<Entity3D>> actors;
		actors.reserve(count);
		for (int i = 0; i < count; ++i)
		{
			auto actor = std::make_unique<Entity3D>("actor");
			auto &collider = actor->addComponent<MeshCollider>();
			collider.bind(mesh);
			collider.setGroupMask(PhysicsComponent3D::PhysicsMask);
			actor->addComponent<PhysicsComponent3D>();
			actor->transform().place({-2, 0, 4.f * i});
			engine.addEntity(actor.get());
			actors.push_back(std::move(actor));
		}
		const auto delta = std::chrono::milliseconds(16);
		double elapsedMs = 0;
		constexpr int Samples = 20;
		for (int sample = 0; sample < Samples; ++sample)
		{
			for (auto &actor : actors)
			{
				actor->getComponent<PhysicsComponent3D>()->setVelocity({sample % 2 == 0 ? 10.f : -10.f, 0, 0});
			}
			UpdateContext context{delta * (sample + 1), delta};
			const auto start = Clock::now();
			engine.updateState(context);
			elapsedMs += std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			EXPECT_EQ(physics.statistics().activeBodies, static_cast<std::size_t>(count));
		}
		EXPECT_EQ(entries, static_cast<std::size_t>(count));
		EXPECT_EQ(exits, 0u);
		std::cout << "[Collider trigger frame] actors=" << count << " mean_ms=" << elapsedMs / Samples << '\n';
	}
}

TEST(ColliderTriggerBenchmark, MovingPhysicalBodiesInsideTrigger)
{
	for (const int count : {16, 64, 256})
	{
		SCOPED_TRACE(count);
		measureTriggerFrame(count);
	}
}
