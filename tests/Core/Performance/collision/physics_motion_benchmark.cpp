#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <numeric>
#include <vector>

#include "../../../Common/collision/mesh_fixtures.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_constants.hpp"
#include "engine/physics_system3d.hpp"
#include "engine/transform3d.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;

	constexpr int WarmupSamples = 3;
	constexpr int MotionSamples = 20;
	constexpr int PenetrationSamples = 30;

	double percentile95(const std::vector<double> &sortedSamples)
	{
		const auto index = static_cast<std::size_t>(std::ceil(0.95 * sortedSamples.size())) - 1;
		return sortedSamples[index];
	}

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
			sparkle_test::collision::addMesh(*entity, sparkle_test::collision::Sphere{{}, 0.5f});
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
		samples.reserve(MotionSamples);
		for (int i = 0; i < WarmupSamples + MotionSamples; ++i)
		{
			UpdateContext context{delta * (i + 1), delta};
			const auto begin = Clock::now();
			physics.updateState(context);
			const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
			if (i >= WarmupSamples)
			{
				samples.push_back(elapsed);
			}
			EXPECT_EQ(physics.statistics().activeBodies, static_cast<std::size_t>(active));
			EXPECT_EQ(physics.statistics().casts, 0u);
			EXPECT_EQ(physics.statistics().penetrationIterations, 0u);
			EXPECT_EQ(physics.statistics().penetrationPairVisits, 0u);
			EXPECT_EQ(physics.statistics().iterations, active == 0 ? 0u : 1u);
		}
		std::sort(samples.begin(), samples.end());
		std::cout << "[Physics motion benchmark] bodies=" << count << " active=" << active
				  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
				  << " p95_ms=" << percentile95(samples)
				  << " max_ms=" << samples.back() << '\n';
		std::vector<double> engineSamples;
		engineSamples.reserve(MotionSamples);
		for (int i = 0; i < WarmupSamples + MotionSamples; ++i)
		{
			UpdateContext context{delta * (WarmupSamples + MotionSamples + i + 1), delta};
			const auto begin = Clock::now();
			engine.updateState(context);
			const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
			if (i >= WarmupSamples)
			{
				engineSamples.push_back(elapsed);
			}
			EXPECT_EQ(physics.statistics().activeBodies, static_cast<std::size_t>(active));
			EXPECT_EQ(physics.statistics().casts, 0u);
		}
		std::sort(engineSamples.begin(), engineSamples.end());
		std::cout << "[Physics motion benchmark] bodies=" << count << " active=" << active
				  << " full_engine_mean_ms=" << std::accumulate(engineSamples.begin(), engineSamples.end(), 0.0) / engineSamples.size()
				  << " full_engine_p95_ms=" << percentile95(engineSamples) << " full_engine_max_ms=" << engineSamples.back() << '\n';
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
		measure(100000, 100);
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
				sparkle_test::collision::addMesh(*body, sparkle_test::collision::Sphere{{}, 0.5f});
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
			EXPECT_LE(system.statistics().casts, static_cast<std::size_t>(pairs * 2));
			EXPECT_LE(system.statistics().iterations, 2u);
			EXPECT_EQ(system.statistics().penetrationIterations, 0u);
			for (std::size_t i = 0; i < bodies.size(); ++i)
			{
				EXPECT_NEAR(bodies[i]->transform().position().x, i % 2 == 0 ? -0.5 : 0.5, 1e-4);
				EXPECT_EQ(bodies[i]->getComponent<PhysicsComponent3D>()->velocity(), Vector3{});
			}
		}
		std::sort(samples.begin(), samples.end());
		std::cout << "[Physics motion simultaneous contacts] pairs=" << pairs << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size() << " p95_ms=" << percentile95(samples) << " max_ms=" << samples.back() << '\n';
	}

	struct PenetrationSample
	{
		double milliseconds;
		PhysicsSystem3D::Statistics statistics;
		double residualDepth;
	};

	void reportPenetration(const char *scenario, int count, const std::vector<PenetrationSample> &samples)
	{
		std::vector<double> times;
		std::size_t iterations = 0, maxIterations = 0, visits = 0, corrections = 0, remaining = 0, cyclePeriod = 0, supportAccelerations = 0;
		double residual = 0;
		for (const auto &sample : samples)
		{
			times.push_back(sample.milliseconds);
			iterations += sample.statistics.penetrationIterations;
			maxIterations = (std::max)(maxIterations, sample.statistics.penetrationIterations);
			visits += sample.statistics.penetrationPairVisits;
			corrections += sample.statistics.penetrationCorrections;
			remaining = (std::max)(remaining, sample.statistics.penetrationPairs);
			cyclePeriod = (std::max)(cyclePeriod, sample.statistics.penetrationCyclePeriod);
			supportAccelerations += sample.statistics.penetrationSupportAccelerations;
			residual = (std::max)(residual, sample.residualDepth);
		}
		std::sort(times.begin(), times.end());
		const auto p95 = static_cast<std::size_t>(std::ceil(0.95 * times.size())) - 1;
		std::cout << "[Physics penetration benchmark] scenario=" << scenario << " groups=" << count
				  << " samples=" << times.size() << " mean_ms=" << std::accumulate(times.begin(), times.end(), 0.0) / times.size()
				  << " median_ms=" << (times[(times.size() - 1) / 2] + times[times.size() / 2]) * 0.5
				  << " p95_ms=" << times[p95] << " max_ms=" << times.back()
				  << " mean_iterations=" << static_cast<double>(iterations) / times.size()
				  << " max_iterations=" << maxIterations
				  << " mean_pair_visits=" << static_cast<double>(visits) / times.size()
				  << " mean_corrections=" << static_cast<double>(corrections) / times.size()
				  << " max_remaining_pairs=" << remaining << " cycle_period=" << cyclePeriod
				  << " mean_support_accelerations=" << static_cast<double>(supportAccelerations) / times.size() << " max_residual_depth=" << residual << '\n';
	}

	Entity3D &addSphere(EngineHeadless &engine, std::vector<std::unique_ptr<Entity3D>> &bodies, Vector3 position, bool movable)
	{
		auto body = std::make_unique<Entity3D>("penetration benchmark body");
		body->transform().place(position);
		sparkle_test::collision::addMesh(*body, sparkle_test::collision::Sphere{{}, 0.5f});
		if (movable)
		{
			body->addComponent<PhysicsComponent3D>();
		}
		engine.addEntity(body.get());
		bodies.push_back(std::move(body));
		return *bodies.back();
	}

	double residualDepth(const Entity3D &a, const Entity3D &b)
	{
		return (std::max)(0.0, 1.0 - (a.transform().position() - b.transform().position()).length());
	}

	// Isolate the publication path from the motion/penetration solver:
	// transform invalidation, BVH maintenance and contact reconciliation.
	TEST(PhysicsMotionBenchmark, ContactPublicationCost)
	{
		constexpr int count = 1000;
		for (const bool overlapping : {false, true})
		{
			EngineHeadless engine;
			std::vector<std::unique_ptr<Entity3D>> bodies;
			bodies.reserve(count * 2);
			for (int i = 0; i < count; ++i)
			{
				const float y = static_cast<float>(i * 4);
				addSphere(engine, bodies, {0, y, 0}, false);
				addSphere(engine, bodies, {overlapping ? 0.6f : 2.0f, y, 0}, false);
			}
			std::vector<double> samples;
			for (int sample = 0; sample < WarmupSamples + MotionSamples; ++sample)
			{
				const float x = (overlapping ? 0.6f : 2.0f) + (sample % 2 == 0 ? 0.05f : 0.0f);
				const auto begin = Clock::now();
				for (int i = 0; i < count; ++i)
				{
					bodies[2 * i + 1]->transform().place({x, static_cast<float>(i * 4), 0});
				}
				const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
				if (sample >= WarmupSamples)
				{
					samples.push_back(elapsed);
				}
				for (const auto &body : bodies)
				{
					EXPECT_EQ(body->getComponent<spk::MeshCollider>()->penetrationCount(), overlapping ? 1u : 0u);
				}
			}
			std::sort(samples.begin(), samples.end());
			std::cout << "[Physics contact publication benchmark] groups=" << count << " overlapping=" << overlapping
					  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
					  << " p95_ms=" << percentile95(samples) << " max_ms=" << samples.back() << '\n';
		}
	}

	void measurePairs(int count, bool bothMovable, int background)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		std::vector<std::unique_ptr<Entity3D>> bodies;
		bodies.reserve(count * 2 + background);
		for (int i = 0; i < count; ++i)
		{
			addSphere(engine, bodies, {-0.3f, static_cast<float>(i * 4), 0}, true);
			addSphere(engine, bodies, {0.3f, static_cast<float>(i * 4), 0}, bothMovable);
		}
		for (int i = 0; i < background; ++i)
		{
			addSphere(engine, bodies, {20.0f + static_cast<float>(i % 100) * 4, static_cast<float>(i / 100) * 4, 0}, true);
		}
		const auto delta = std::chrono::milliseconds(16);
		std::vector<PenetrationSample> samples;
		for (int sample = 0; sample < WarmupSamples + PenetrationSamples; ++sample)
		{
			for (int i = 0; i < count; ++i)
			{
				bodies[2 * i]->transform().place({-0.3f, static_cast<float>(i * 4), 0});
				bodies[2 * i + 1]->transform().place({0.3f, static_cast<float>(i * 4), 0});
			}
			UpdateContext context{delta * (sample + 1), delta};
			const auto begin = Clock::now();
			system.updateState(context);
			const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
			const auto stats = system.statistics();
			EXPECT_EQ(stats.activeBodies, 0u);
			EXPECT_EQ(stats.casts, 0u);
			EXPECT_EQ(stats.initialPenetrationPairs, static_cast<std::size_t>(count));
			EXPECT_EQ(stats.penetrationIterations, 1u);
			EXPECT_EQ(stats.penetrationPairVisits, static_cast<std::size_t>(count));
			EXPECT_EQ(stats.penetrationCorrections, static_cast<std::size_t>(count));
			EXPECT_EQ(stats.penetrationPairs, 0u);
			double residual = 0;
			for (int i = 0; i < count; ++i)
			{
				EXPECT_NEAR(bodies[2 * i]->transform().position().x, bothMovable ? -0.5f : -0.7f, 1e-4f);
				EXPECT_NEAR(bodies[2 * i + 1]->transform().position().x, bothMovable ? 0.5f : 0.3f, 1e-4f);
				residual = (std::max)(residual, residualDepth(*bodies[2 * i], *bodies[2 * i + 1]));
			}
			EXPECT_LE(residual, 1e-4);
			if (sample >= WarmupSamples)
			{
				samples.push_back({elapsed, stats, residual});
			}
			// A resolved scene must incur no subsequent solver work.
			system.updateState(context);
			EXPECT_EQ(system.statistics().penetrationIterations, 0u);
			EXPECT_EQ(system.statistics().penetrationPairVisits, 0u);
		}
		std::cout << "[Physics penetration scene] background=" << background << '\n';
		reportPenetration(bothMovable ? "physical-physical" : "physical-static", count, samples);
	}

	TEST(PhysicsMotionBenchmark, StationaryPenetrationPairs)
	{
		for (const int count : {10, 100, 1000})
		{
			measurePairs(count, true, 0);
		}
	}

	TEST(PhysicsMotionBenchmark, StaticObstaclePenetrationPairs)
	{
		for (const int count : {10, 100, 1000})
		{
			measurePairs(count, false, 0);
		}
	}

	TEST(PhysicsMotionBenchmark, SparsePenetrationsInLargeWorld)
	{
		measurePairs(10, true, 10000);
		measurePairs(10, true, 100000);
	}

	TEST(PhysicsMotionBenchmark, CascadingPenetrationChains)
	{
		for (const int count : {10, 100})
		{
			EngineHeadless engine;
			auto &system = engine.addSystem<PhysicsSystem3D>();
			std::vector<std::unique_ptr<Entity3D>> bodies;
			for (int i = 0; i < count; ++i)
			{
				const float y = static_cast<float>(i * 4);
				addSphere(engine, bodies, {0, y, 0}, false);
				addSphere(engine, bodies, {0.6f, y, 0}, true);
				addSphere(engine, bodies, {1.7f, y, 0}, true);
			}
			const auto delta = std::chrono::milliseconds(16);
			std::vector<PenetrationSample> samples;
			for (int sample = 0; sample < WarmupSamples + PenetrationSamples; ++sample)
			{
				for (int i = 0; i < count; ++i)
				{
					const float y = static_cast<float>(i * 4);
					bodies[3 * i + 1]->transform().place({0.6f, y, 0});
					bodies[3 * i + 2]->transform().place({1.7f, y, 0});
				}
				UpdateContext context{delta * (sample + 1), delta};
				const auto begin = Clock::now();
				engine.updateState(context);
				const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
				const auto stats = system.statistics();
				EXPECT_EQ(stats.initialPenetrationPairs, static_cast<std::size_t>(count));
				EXPECT_GT(stats.penetrationIterations, 1u);
				EXPECT_LE(stats.penetrationIterations, 3u);
				EXPECT_EQ(stats.penetrationSupportAccelerations, static_cast<std::size_t>(count));
				EXPECT_GT(stats.penetrationCorrections, static_cast<std::size_t>(count));
				EXPECT_LE(stats.penetrationPairVisits, static_cast<std::size_t>(count * 2) * Physics::Constants::MaxPenetrationIterations);
				EXPECT_EQ(stats.penetrationPairs, 0u);
				double residual = 0;
				for (int i = 0; i < count; ++i)
				{
					residual = (std::max)(residual, residualDepth(*bodies[3 * i], *bodies[3 * i + 1]));
					residual = (std::max)(residual, residualDepth(*bodies[3 * i + 1], *bodies[3 * i + 2]));
				}
				EXPECT_LE(residual, 1.01e-4);
				if (sample >= WarmupSamples)
				{
					samples.push_back({elapsed, stats, residual});
				}
			}
			reportPenetration("cascading-chain-full-engine", count, samples);
		}
	}

	TEST(PhysicsMotionBenchmark, ImpossibleConstraintsDetectCycle)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		std::vector<std::unique_ptr<Entity3D>> bodies;
		constexpr int count = 100;
		for (int i = 0; i < count; ++i)
		{
			const float y = static_cast<float>(i * 4);
			addSphere(engine, bodies, {-0.75f, y, 0}, false);
			addSphere(engine, bodies, {0, y, 0}, true);
			addSphere(engine, bodies, {0.75f, y, 0}, false);
		}
		const auto delta = std::chrono::milliseconds(16);
		std::vector<PenetrationSample> samples;
		for (int sample = 0; sample < WarmupSamples + PenetrationSamples; ++sample)
		{
			for (int i = 0; i < count; ++i)
			{
				bodies[3 * i + 1]->transform().place({0, static_cast<float>(i * 4), 0});
			}
			UpdateContext context{delta * (sample + 1), delta};
			const auto begin = Clock::now();
			system.updateState(context);
			const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
			const auto stats = system.statistics();
			EXPECT_EQ(stats.initialPenetrationPairs, static_cast<std::size_t>(count * 2));
			EXPECT_LE(stats.penetrationIterations, 5u);
			EXPECT_EQ(stats.penetrationCyclePeriod, 2u);
			EXPECT_LE(stats.penetrationPairVisits, static_cast<std::size_t>(count * 2) * Physics::Constants::MaxPenetrationIterations);
			EXPECT_GE(stats.penetrationPairs, static_cast<std::size_t>(count));
			double residual = 0;
			for (int i = 0; i < count; ++i)
			{
				residual = (std::max)(residual, residualDepth(*bodies[3 * i], *bodies[3 * i + 1]));
				residual = (std::max)(residual, residualDepth(*bodies[3 * i + 1], *bodies[3 * i + 2]));
			}
			EXPECT_GT(residual, 0);
			if (sample >= WarmupSamples)
			{
				samples.push_back({elapsed, stats, residual});
			}
		}
		reportPenetration("impossible", count, samples);
	}
}
