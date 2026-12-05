#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <numeric>
#include <vector>

#include "collision/mesh_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_system3d.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;

	// Disjoint islands keep AABBs overlapping in the miss workload while
	// the actual triangular surfaces remain separated.
	Geometry::Mesh islands(int side, bool lastMatch = false)
	{
		Geometry::Mesh::Builder builder;
		for (int y = 0; y < side; ++y)
		{
			for (int z = 0; z < side; ++z)
			{
				const float u = static_cast<float>(y) + (lastMatch && y == side - 1 && z == side - 1 ? 0.5f : 0.f), v = static_cast<float>(z);
				const auto a = builder.addVertex({0, u, v});
				const auto b = builder.addVertex({0, u + 0.25f, v});
				const auto c = builder.addVertex({0, u, v + 0.25f});
				builder.addTriangle(a, b, c);
			}
		}
		return std::move(builder).build();
	}

	void printSamples(const char *scenario, std::size_t triangles, std::vector<double> samples)
	{
		std::sort(samples.begin(), samples.end());
		std::cout << "[Mesh pair benchmark] scenario=" << scenario << " triangles_per_mesh=" << triangles
				  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
				  << " median_ms=" << (samples[9] + samples[10]) / 2 << " p95_ms=" << samples[18] << " max_ms=" << samples.back() << '\n';
	}

	void measure(int side, bool hit)
	{
		EngineHeadless engine;
		Entity3D source("moving mesh"), target("static mesh");
		const auto mesh = islands(side);
		auto &moving = source.addComponent<MeshCollider>();
		auto &obstacle = target.addComponent<MeshCollider>();
		moving.bind(mesh);
		obstacle.bind(mesh);
		target.transform().place({4, 0, 0});
		const float lateral = hit ? 0.f : 0.5f;
		source.transform().place({0, lateral, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto service = services(&engine)->shapeCast;
		const ShapeCasting::Point displacement{8, 0, 0};
		const auto initial = service->cast(moving, displacement);
		ASSERT_TRUE(initial.unresolved.empty());
		ASSERT_EQ(initial.hits.size(), hit ? 1u : 0u);
		if (hit)
		{
			EXPECT_NEAR(initial.hits.front().geometry.time, 0.5, 1e-9);
			ASSERT_TRUE(initial.hits.front().geometry.normal);
			EXPECT_NEAR(initial.hits.front().geometry.normal->x, -1, 1e-9);
		}

		std::vector<double> castSamples, publicationSamples;
		for (int sample = 0; sample < 23; ++sample)
		{
			const auto castStart = Clock::now();
			const auto result = service->cast(moving, displacement);
			const auto castMs = std::chrono::duration<double, std::milli>(Clock::now() - castStart).count();
			ASSERT_TRUE(result.unresolved.empty());
			ASSERT_EQ(result.hits.size(), hit ? 1u : 0u);
			if (hit)
			{
				EXPECT_NEAR(result.hits.front().geometry.time, 0.5, 1e-9);
			}
			const auto enterStart = Clock::now();
			source.transform().place({4, lateral, 0});
			const auto enterMs = std::chrono::duration<double, std::milli>(Clock::now() - enterStart).count();
			EXPECT_EQ(moving.collisionContactCount(), hit ? 1u : 0u);
			EXPECT_EQ(obstacle.collisionContactCount(), hit ? 1u : 0u);
			source.transform().place({0, lateral, 0});
			EXPECT_EQ(moving.collisionContactCount(), 0u);
			if (sample >= 3)
			{
				castSamples.push_back(castMs);
				publicationSamples.push_back(enterMs);
			}
		}
		printSamples(hit ? "cast_hit" : "cast_miss", mesh.indexCount() / 3, std::move(castSamples));
		printSamples(hit ? "publish_hit" : "publish_miss", mesh.indexCount() / 3, std::move(publicationSamples));
	}
}

TEST(MeshPairBenchmark, LinearCastAndContactPublication)
{
	for (const int side : {2, 4, 8, 16, 32})
	{
		SCOPED_TRACE(side);
		measure(side, true);
		measure(side, false);
	}
}

TEST(MeshPairBenchmark, PhysicsUpdateWithIndependentMeshPairs)
{
	for (const int count : {1, 16, 64, 100, 500, 1000, 2000})
	{
		SCOPED_TRACE(count);
		EngineHeadless engine;
		auto &physics = engine.addSystem<PhysicsSystem3D>();
		const auto sourceMesh = islands(4);
		const auto targetMesh = islands(8);
		std::vector<std::unique_ptr<Entity3D>> sources, targets;
		sources.reserve(count);
		targets.reserve(count);
		for (int i = 0; i < count; ++i)
		{
			const float z = 16.f * i;
			auto source = std::make_unique<Entity3D>("moving mesh");
			source->addComponent<MeshCollider>().bind(sourceMesh);
			source->addComponent<PhysicsComponent3D>();
			source->transform().place({0, 0, z});
			engine.addEntity(source.get());
			sources.push_back(std::move(source));
			auto target = std::make_unique<Entity3D>("static mesh");
			target->addComponent<MeshCollider>().bind(targetMesh);
			target->transform().place({4, 0, z});
			engine.addEntity(target.get());
			targets.push_back(std::move(target));
		}
		std::vector<double> samples;
		double queryMs = 0, publicationMs = 0, snapshotMs = 0;
		const auto delta = std::chrono::milliseconds(16);
		for (int sample = 0; sample < 23; ++sample)
		{
			for (int i = 0; i < count; ++i)
			{
				sources[i]->transform().place({0, 0, 16.f * i});
				sources[i]->getComponent<PhysicsComponent3D>()->setVelocity({500, 0, 0});
			}
			UpdateContext context{delta * (sample + 1), delta};
			const auto start = Clock::now();
			engine.updateState(context);
			const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			if (sample >= 3)
			{
				samples.push_back(ms);
				queryMs += physics.statistics().staticQueryNs / 1e6;
				publicationMs += physics.statistics().publicationNs / 1e6;
				snapshotMs += physics.statistics().snapshotNs / 1e6;
			}
			for (const auto &source : sources)
			{
				EXPECT_NEAR(source->transform().position().x, 4, 1e-4);
				EXPECT_NEAR(source->getComponent<PhysicsComponent3D>()->velocity().x, 0, 1e-4);
				EXPECT_EQ(source->getComponent<MeshCollider>()->collisionContactCount(), 1u);
			}
		}
		std::sort(samples.begin(), samples.end());
		std::cout << "[Mesh pair physics] pairs=" << count << " source_triangles=16 target_triangles=64"
				  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
				  << " median_ms=" << (samples[9] + samples[10]) / 2 << " p95_ms=" << samples[18] << " max_ms=" << samples.back()
				  << " mean_static_query_ms=" << queryMs / samples.size() << " mean_publication_ms=" << publicationMs / samples.size()
				  << " mean_snapshot_ms=" << snapshotMs / samples.size() << '\n';
	}
}

TEST(MeshPairBenchmark, PersistentContactPublication)
{
	for (const int side : {2, 4, 8, 16, 32})
	{
		SCOPED_TRACE(side);
		EngineHeadless engine;
		Entity3D source("moving mesh"), target("static mesh");
		const auto mesh = islands(side);
		auto &moving = source.addComponent<MeshCollider>();
		auto &obstacle = target.addComponent<MeshCollider>();
		moving.bind(mesh);
		obstacle.bind(islands(side, true));
		source.transform().place({0, 0.5f, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		ASSERT_EQ(moving.contactCount(), 1u);
		int transitions = 0;
		auto enter = moving.OnContact().subscribe(Collision::Status::Entry, [&](const CollisionHit &) {
			++transitions;
		});
		auto exit = moving.OnContact().subscribe(Collision::Status::Exit, [&](const CollisionHit &) {
			++transitions;
		});
		std::vector<double> samples;
		for (int sample = 0; sample < 23; ++sample)
		{
			const auto start = Clock::now();
			source.transform().place({0, sample % 2 == 0 ? 0.55f : 0.5f, 0});
			const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			ASSERT_EQ(moving.contactCount(), 1u);
			ASSERT_EQ(obstacle.contactCount(), 1u);
			if (sample >= 3)
			{
				samples.push_back(ms);
			}
		}
		EXPECT_EQ(transitions, 0);
		printSamples("publish_persistent", mesh.indexCount() / 3, std::move(samples));
	}
}

TEST(MeshPairBenchmark, LayeredSweepPrunesLaterImpacts)
{
	for (const int count : {64, 256, 1024})
	{
		SCOPED_TRACE(count);
		EngineHeadless engine;
		Entity3D source("moving triangle mesh"), target("layered mesh");
		auto &moving = source.addComponent<MeshCollider>();
		auto &obstacle = target.addComponent<MeshCollider>();
		moving.bind(islands(1));
		Geometry::Mesh::Builder builder;
		for (int x = count; x >= 1; --x)
		{
			const float distance = static_cast<float>(x);
			const auto a = builder.addVertex({distance, 0, 0});
			const auto b = builder.addVertex({distance, 0.25f, 0});
			const auto c = builder.addVertex({distance, 0, 0.25f});
			builder.addTriangle(a, b, c);
		}
		obstacle.bind(std::move(builder).build());
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto service = services(&engine)->shapeCast;
		const ShapeCasting::Point displacement{static_cast<double>(count + 1), 0, 0};
		std::vector<double> samples;
		for (int sample = 0; sample < 23; ++sample)
		{
			const auto start = Clock::now();
			const auto result = service->cast(moving, displacement);
			const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			ASSERT_TRUE(result.unresolved.empty());
			ASSERT_EQ(result.hits.size(), 1u);
			EXPECT_NEAR(result.hits.front().geometry.time, 1.0 / (count + 1), 1e-9);
			ASSERT_TRUE(result.hits.front().geometry.normal);
			EXPECT_NEAR(result.hits.front().geometry.normal->x, -1, 1e-9);
			if (sample >= 3)
			{
				samples.push_back(ms);
			}
		}
		printSamples("cast_layered", count, std::move(samples));
	}
}
