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

	TEST(PhysicsMotionBenchmark, SimultaneousIndependentContacts)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		constexpr int pairs = 200;
		std::vector<std::unique_ptr<Entity3D>> bodies;
		bodies.reserve(pairs * 2);
		for (int i = 0; i < pairs; ++i)
		{
			for (int side : {-1, 1})
			{
				auto body = std::make_unique<Entity3D>("contact body");
				body->transform().place({static_cast<float>(side), static_cast<float>(i * 4), 0});
				body->addComponent<SphereCollider>().setRadius(0.5f);
				body->addComponent<PhysicsComponent3D>().setVelocity({-2.0f * side, 0, 0});
				engine.addEntity(body.get());
				bodies.push_back(std::move(body));
			}
		}
		const auto delta = std::chrono::seconds(1);
		std::vector<double> samples;
		for (int sample = 0; sample < 10; ++sample)
		{
			for (std::size_t i = 0; i < bodies.size(); ++i)
			{
				const float side = i % 2 == 0 ? -1.0f : 1.0f;
				bodies[i]->transform().place({side, static_cast<float>(i / 2 * 4), 0});
				bodies[i]->getComponent<PhysicsComponent3D>()->setVelocity({-2 * side, 0, 0});
			}
			UpdateContext context{delta * (sample + 1), delta};
			const auto begin = Clock::now();
			engine.updateState(context);
			samples.push_back(std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
			EXPECT_EQ(system.statistics().activeBodies, bodies.size());
			EXPECT_GE(system.statistics().casts, static_cast<std::size_t>(pairs));
			for (std::size_t i = 0; i < bodies.size(); ++i)
			{
				EXPECT_NEAR(bodies[i]->transform().position().x, i % 2 == 0 ? -0.5 : 0.5, 1e-4);
				EXPECT_EQ(bodies[i]->getComponent<PhysicsComponent3D>()->velocity(), Vector3{});
			}
		}
		std::sort(samples.begin(), samples.end());
		std::cout << "[Physics motion simultaneous contacts] pairs=" << pairs << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size() << " p95_ms=" << samples[(samples.size() - 1) * 95 / 100] << " max_ms=" << samples.back() << '\n';
	}

	TEST(PhysicsMotionBenchmark, StationaryPenetrationPairs)
	{
		for (const int count : {100, 1000})
		{
			EngineHeadless engine;
			auto &system = engine.addSystem<PhysicsSystem3D>();
			std::vector<std::unique_ptr<Entity3D>> bodies;
			bodies.reserve(count * 2);
			for (int i = 0; i < count; ++i)
			{
				for (const float x : {-0.3f, 0.3f})
				{
					auto body = std::make_unique<Entity3D>("penetrated body");
					body->transform().place({x, static_cast<float>(i * 4), 0});
					body->addComponent<SphereCollider>().setRadius(0.5f);
					body->addComponent<PhysicsComponent3D>();
					engine.addEntity(body.get());
					bodies.push_back(std::move(body));
				}
			}
			const auto delta = std::chrono::milliseconds(16);
			UpdateContext context{delta, delta};
			const auto begin = Clock::now();
			system.updateState(context);
			const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
			EXPECT_EQ(system.statistics().activeBodies, 0u);
			EXPECT_EQ(system.statistics().penetrationCorrections, static_cast<std::size_t>(count));
			EXPECT_EQ(system.statistics().penetrationPairs, 0u);
			for (std::size_t i = 0; i < bodies.size(); ++i)
			{
				EXPECT_NEAR(bodies[i]->transform().position().x, i % 2 == 0 ? -0.5f : 0.5f, 1e-4f);
			}
			std::cout << "[Physics penetration benchmark] pairs=" << count << " ms=" << elapsed << '\n';
		}
	}
}
