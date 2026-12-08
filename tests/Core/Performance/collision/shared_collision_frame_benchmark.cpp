#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
#include <memory>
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
	using Clock = std::chrono::steady_clock;

	void measureSharedFrame(int count)
	{
		EngineHeadless engine;
		auto &physics = engine.addSystem<PhysicsSystem3D>();
		auto &triggerSystem = engine.addSystem<TriggerSystem3D>();
		Entity3D sensor("zone");
		auto &boundary = sensor.addComponent<MeshCollider>();
		boundary.bind(Geometry::Primitives::box({}, {12, 4, 4.f * count + 4}));
		boundary.setGroupMask(TriggerComponent3D::TriggerMask);
		sensor.transform().place({0, 0, 2.f * (count - 1)});
		auto &trigger = sensor.addComponent<TriggerComponent3D>();
		trigger.setFilter({.groups = PhysicsComponent3D::PhysicsMask});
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
		std::size_t entries = 0;
		auto entry = trigger.OnEntry().subscribe([&](const TriggerHit &) {
			++entries;
		});
		const auto delta = std::chrono::milliseconds(16);
		double elapsedMs = 0;
		CollisionSystem3D::SharedStatistics total;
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
			const auto stats = physics.sharedStatistics();
			total.shapeCollections += stats.shapeCollections;
			total.shapeCacheHits += stats.shapeCacheHits;
			total.crossSystemShapeHits += stats.crossSystemShapeHits;
			total.bvhTraversals += stats.bvhTraversals;
			total.bvhCacheHits += stats.bvhCacheHits;
			total.crossSystemBVHHits += stats.crossSystemBVHHits;
			total.candidates += stats.candidates;
			EXPECT_EQ(triggerSystem.statistics().unresolvedSweeps, 0u);
			EXPECT_EQ(physics.statistics().activeBodies, static_cast<std::size_t>(count));
		}
		EXPECT_EQ(entries, static_cast<std::size_t>(count));
		EXPECT_GE(total.crossSystemShapeHits, static_cast<std::size_t>(count * Samples));
		std::cout << "[Shared collision frame] actors=" << count
				  << " mean_ms=" << elapsedMs / Samples
				  << " shape_collections=" << total.shapeCollections
				  << " shape_cache_hits=" << total.shapeCacheHits
				  << " cross_system_shape_hits=" << total.crossSystemShapeHits
				  << " bvh_traversals=" << total.bvhTraversals
				  << " bvh_cache_hits=" << total.bvhCacheHits
				  << " cross_system_bvh_hits=" << total.crossSystemBVHHits
				  << " candidates=" << total.candidates << '\n';
	}
}

TEST(SharedCollisionFrameBenchmark, MovingPhysicalBodiesInsideTrigger)
{
	for (const int count : {16, 64, 256})
	{
		SCOPED_TRACE(count);
		measureSharedFrame(count);
	}
}
