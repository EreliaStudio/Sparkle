#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <numeric>
#include <vector>

#include "../../../../Common/engine/collision/mesh_fixtures.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics/physics_component3d.hpp"
#include "engine/physics/physics_system3d.hpp"
#include "engine/transform3d.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;

	constexpr int WarmupSamples = 3;
	constexpr int MotionSamples = 20;

	double percentile95(const std::vector<double> &sortedSamples)
	{
		const auto index = static_cast<std::size_t>(std::ceil(0.95 * sortedSamples.size())) - 1;
		return sortedSamples[index];
	}

	void measure(int count, int active)
	{
		EngineHeadless engine;
		auto &physics = engine.addSystem<PhysicsSystem3D>();
		const Geometry::Mesh sphere = sparkle_test::collision::Sphere{};
		std::vector<std::unique_ptr<Entity>> clusters;
		std::vector<std::unique_ptr<Entity3D>> entities;
		entities.reserve(count);
		for (int i = 0; i < count; ++i)
		{
			if (i % 256 == 0)
			{
				auto &cluster = clusters.emplace_back(std::make_unique<Entity>("body cluster"));
				engine.addEntity(cluster.get());
			}
			auto entity = std::make_unique<Entity3D>("body", clusters.back().get());
			entity->transform().place({static_cast<float>(i % 100) * 4, static_cast<float>(i / 100) * 4, 0});
			sparkle_test::collision::addPhysicalMesh(*entity, sphere);
			auto &component = entity->addComponent<PhysicsComponent3D>();
			if (i < active)
			{
				component.setVelocity({0, 0, 1});
			}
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

	void measureTraversal(int count, bool walking, bool gravity)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		std::vector<std::unique_ptr<Entity3D>> bodies;
		std::vector<std::unique_ptr<Entity3D>> floors;
		for (int i = 0; i < count; ++i)
		{
			const float x = static_cast<float>(i % 40) * 4;
			const float z = static_cast<float>(i / 40) * 10;
			auto floor = std::make_unique<Entity3D>("floor");
			floor->transform().place({x, 0, z});
			sparkle_test::collision::addPhysicalMesh(*floor, sparkle_test::collision::Box{{}, {3, 1, 8}});
			engine.addEntity(floor.get());
			floors.push_back(std::move(floor));
			auto body = std::make_unique<Entity3D>("body");
			body->transform().place({x, 1, z});
			sparkle_test::collision::addPhysicalMesh(*body, sparkle_test::collision::Box{});
			auto &physics = body->addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(gravity);
			physics.setStepHeight(gravity ? 0.3f : 0.0f);
			if (walking)
			{
				physics.setVelocity({0, 0, 1});
			}
			engine.addEntity(body.get());
			bodies.push_back(std::move(body));
		}
		const auto delta = std::chrono::milliseconds(16);
		std::vector<double> samples;
		std::size_t casts = 0, candidates = 0, iterations = 0, groundProbes = 0, stepAttempts = 0, acceptedSteps = 0, snapCorrections = 0;
		for (int i = 0; i < WarmupSamples + MotionSamples; ++i)
		{
			UpdateContext context{delta * (i + 1), delta};
			const auto start = Clock::now();
			engine.updateState(context);
			const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			if (i >= WarmupSamples)
			{
				samples.push_back(elapsed);
				casts += system.statistics().casts;
				candidates += system.statistics().staticCandidates + system.statistics().movingPairCandidates;
				iterations += system.statistics().iterations;
				groundProbes += system.statistics().groundProbes;
				stepAttempts += system.statistics().stepAttempts;
				acceptedSteps += system.statistics().acceptedSteps;
				snapCorrections += system.statistics().snapCorrections;
			}
		}
		std::sort(samples.begin(), samples.end());
		const auto total = std::accumulate(samples.begin(), samples.end(), 0.0);
		std::cout << "[Physics traversal benchmark] bodies=" << count << " walking=" << walking << " gravity=" << gravity
				  << " total_ms=" << total << " mean_ms=" << total / samples.size()
				  << " mean_per_body_ms=" << total / samples.size() / count
				  << " median_ms=" << (samples[(samples.size() - 1) / 2] + samples[samples.size() / 2]) / 2
				  << " p95_ms=" << percentile95(samples) << " max_ms=" << samples.back()
				  << " casts=" << casts << " candidates=" << candidates << " iterations=" << iterations
				  << " ground_probes=" << groundProbes << " step_attempts=" << stepAttempts << " accepted_steps=" << acceptedSteps << " snap_corrections=" << snapCorrections << '\n';
		if (gravity && !walking)
		{
			EXPECT_EQ(casts, 0u);
			for (const auto &body : bodies)
			{
				EXPECT_TRUE(body->getComponent<PhysicsComponent3D>()->isGrounded());
			}
		}
	}

	TEST(PhysicsMotionBenchmark, EnvironmentalTraversal)
	{
		for (const int count : {1, 16, 64, 100, 500, 1000})
		{
			measureTraversal(count, false, true);
			measureTraversal(count, true, true);
			measureTraversal(count, true, false);
		}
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
				sparkle_test::collision::addPhysicalMesh(*body, sparkle_test::collision::Sphere{{}, 0.5f});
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

	Entity3D &addSphere(EngineHeadless &engine, std::vector<std::unique_ptr<Entity3D>> &bodies, Vector3 position, bool movable, Entity *parent = nullptr)
	{
		static const Geometry::Mesh mesh = sparkle_test::collision::Sphere{};
		auto body = std::make_unique<Entity3D>("surface contact benchmark body", parent);
		body->transform().place(position);
		sparkle_test::collision::addPhysicalMesh(*body, mesh);
		if (movable)
		{
			body->addComponent<PhysicsComponent3D>();
		}
		if (parent == nullptr)
		{
			engine.addEntity(body.get());
		}
		bodies.push_back(std::move(body));
		return *bodies.back();
	}

	// Measure transform invalidation, BVH maintenance and surface contact reconciliation.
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
					const auto &collider = *body->getComponent<MeshCollider>();
					EXPECT_EQ(collider.contactCount(), overlapping ? 1u : 0u);
				}
			}
			std::sort(samples.begin(), samples.end());
			std::cout << "[Physics contact publication benchmark] groups=" << count << " overlapping=" << overlapping
					  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
					  << " p95_ms=" << percentile95(samples) << " max_ms=" << samples.back() << '\n';
		}
	}

	void measureStationarySurfaceContacts(int count, bool bothMovable, int background)
	{
		EngineHeadless engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		std::vector<std::unique_ptr<Entity3D>> backgroundParents;
		std::vector<std::unique_ptr<Entity3D>> bodies;
		bodies.reserve(count * 2 + background);
		for (int i = 0; i < count; ++i)
		{
			const auto y = static_cast<float>(i * 4);
			addSphere(engine, bodies, {-0.5f, y, 0}, true);
			addSphere(engine, bodies, {0.5f, y, 0}, bothMovable);
		}
		for (int i = 0; i < background; ++i)
		{
			// A shallow hierarchy avoids repeatedly sorting 100,000 siblings
			// during setup while retaining one world BVH leaf per mesh.
			if (i % 256 == 0)
			{
				auto &parent = backgroundParents.emplace_back(std::make_unique<Entity3D>("background group"));
				engine.addEntity(parent.get());
			}
			addSphere(engine, bodies, {20.0f + static_cast<float>(i % 100) * 4, static_cast<float>(i / 100) * 4, 0}, true, backgroundParents.back().get());
		}
		const auto delta = std::chrono::milliseconds(16);
		std::vector<double> samples;
		for (int sample = 0; sample < WarmupSamples + MotionSamples; ++sample)
		{
			UpdateContext context{delta * (sample + 1), delta};
			const auto begin = Clock::now();
			system.updateState(context);
			const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
			if (sample >= WarmupSamples)
			{
				samples.push_back(elapsed);
			}
			const auto stats = system.statistics();
			EXPECT_EQ(stats.activeBodies, 0u);
			EXPECT_EQ(stats.casts, 0u);
			EXPECT_EQ(stats.penetrationPairVisits, 0u);
			EXPECT_EQ(stats.penetrationCorrections, 0u);
		}
		for (int i = 0; i < count; ++i)
		{
			EXPECT_FLOAT_EQ(bodies[2 * i]->transform().position().x, -0.5f);
			EXPECT_FLOAT_EQ(bodies[2 * i + 1]->transform().position().x, 0.5f);
			EXPECT_EQ(bodies[2 * i]->getComponent<MeshCollider>()->contactCount(), 1u);
			EXPECT_EQ(bodies[2 * i + 1]->getComponent<MeshCollider>()->contactCount(), 1u);
		}
		std::ranges::sort(samples);
		std::cout << "[Physics stationary surface contacts] groups=" << count << " both_movable=" << bothMovable << " background=" << background
				  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
				  << " p95_ms=" << percentile95(samples) << " max_ms=" << samples.back() << '\n';
	}

	TEST(PhysicsMotionBenchmark, StationarySurfaceContacts)
	{
		for (const int count : {10, 100, 1000})
		{
			measureStationarySurfaceContacts(count, true, 0);
			measureStationarySurfaceContacts(count, false, 0);
		}
		measureStationarySurfaceContacts(10, true, 10000);
		measureStationarySurfaceContacts(10, true, 100000);
	}

	TEST(PhysicsMotionBenchmark, IndependentSurfaceCorrections)
	{
		for (const int count : {10, 100, 1000})
		{
			EngineHeadless engine;
			auto &system = engine.addSystem<PhysicsSystem3D>();
			std::vector<std::unique_ptr<Entity3D>> bodies;
			bodies.reserve(count * 2);
			for (int i = 0; i < count; ++i)
			{
				const auto y = static_cast<float>(i * 4);
				addSphere(engine, bodies, {-0.7f, y, 0}, true);
				addSphere(engine, bodies, {0.3f, y, 0}, false);
			}
			std::vector<double> samples;
			const auto delta = std::chrono::milliseconds(16);
			for (int sample = 0; sample < WarmupSamples + MotionSamples; ++sample)
			{
				for (int i = 0; i < count; ++i)
				{
					bodies[2 * i]->transform().place({-0.3f, static_cast<float>(i * 4), 0});
				}
				UpdateContext context{delta * (sample + 1), delta};
				const auto begin = Clock::now();
				system.updateState(context);
				const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
				if (sample >= WarmupSamples)
				{
					samples.push_back(elapsed);
				}
				EXPECT_EQ(system.statistics().penetrationCorrections, static_cast<std::size_t>(count));
				EXPECT_EQ(system.statistics().penetrationPairs, 0u);
				for (int i = 0; i < count; ++i)
				{
					EXPECT_NEAR(bodies[2 * i]->transform().position().x, -0.7, 1e-6);
				}
			}
			std::ranges::sort(samples);
			std::cout << "[Physics surface corrections] groups=" << count
					  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
					  << " p95_ms=" << percentile95(samples) << " max_ms=" << samples.back() << '\n';
		}
	}
}
