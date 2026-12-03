#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <numeric>
#include <vector>

#include "collision/sphere_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_system3d.hpp"
#include "engine/transform3d.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;

	void measure(int count, int active)
	{
		EngineHeadless engine;
		auto &physics = engine.addSystem<PhysicsSystem3D>();
		std::vector<std::unique_ptr<Entity3D>> entities;
		entities.reserve(count);
		for (int i = 0; i < count; ++i)
		{
			auto entity = std::make_unique<Entity3D>("body");
			entity->transform().place({static_cast<float>(i % 100) * 4, static_cast<float>(i / 100) * 4, 0});
			entity->addComponent<SphereCollider>().setRadius(0.5f);
			auto &component = entity->addComponent<PhysicsComponent3D>();
			if (i < active)
			{
				component.setVelocity({0, 0, 1});
			}
			engine.addEntity(entity.get());
			entities.push_back(std::move(entity));
		}
		std::vector<double> samples;
		const auto delta = std::chrono::milliseconds(16);
		for (int i = 0; i < 20; ++i)
		{
			UpdateContext context{delta * (i + 1), delta};
			const auto begin = Clock::now();
			physics.updateState(context);
			samples.push_back(std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
			EXPECT_EQ(physics.statistics().activeBodies, static_cast<std::size_t>(active));
			EXPECT_EQ(physics.statistics().casts, 0u);
		}
		std::sort(samples.begin(), samples.end());
		std::cout << "[Physics motion benchmark] bodies=" << count << " active=" << active
				  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
				  << " p95_ms=" << samples[(samples.size() - 1) * 95 / 100]
				  << " max_ms=" << samples.back() << '\n';
		UpdateContext context{delta * 21, delta};
		const auto begin = Clock::now();
		engine.updateState(context);
		std::cout << "[Physics motion benchmark] bodies=" << count << " active=" << active
				  << " full_engine_frame_ms=" << std::chrono::duration<double, std::milli>(Clock::now() - begin).count() << '\n';
	}

	TEST(PhysicsMotionBenchmark, InactiveBodies)
	{
		for (const int count : {100, 1000, 10000, 100000})
		{
			measure(count, 0);
		}
	}

	TEST(PhysicsMotionBenchmark, SparseMotion)
	{
		for (const int count : {100, 1000, 10000})
		{
			measure(count, count / 100);
		}
	}

	TEST(PhysicsMotionBenchmark, AllMoving)
	{
		for (const int count : {100, 1000, 10000})
		{
			measure(count, count);
		}
	}
}
