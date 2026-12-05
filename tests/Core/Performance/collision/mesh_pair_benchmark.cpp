#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <numeric>
#include <vector>

#include "collision/mesh_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;

	// Disjoint islands keep AABBs overlapping in the miss workload while
	// the actual triangular surfaces remain separated.
	Geometry::Mesh islands(int side)
	{
		Geometry::Mesh::Builder builder;
		for (int y = 0; y < side; ++y)
		{
			for (int z = 0; z < side; ++z)
			{
				const float u = static_cast<float>(y), v = static_cast<float>(z);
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
