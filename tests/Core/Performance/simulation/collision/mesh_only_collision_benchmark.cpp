#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <vector>

#include "geometry/primitive_mesh.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/collision/spatial_query_services.hpp"
#include "simulation/services.hpp"
#include "simulation/simulation.hpp"

TEST(MeshOnlyCollisionBenchmark, SparseMeshSceneBuildAndQueries)
{
	using Clock = std::chrono::steady_clock;
	for (const std::size_t count : {100u, 1000u, 2000u})
	{
		spk::Simulation engine;
		const auto mesh = spk::Geometry::Primitives::cube({}, 1);
		std::vector<std::unique_ptr<spk::Entity3D>> entities;
		entities.reserve(count);
		const auto start = Clock::now();
		for (std::size_t i = 0; i < count; ++i)
		{
			auto entity = std::make_unique<spk::Entity3D>("obstacle");
			entity->transform().place({static_cast<float>(i * 3), 0, 0});
			entity->addComponent<spk::MeshCollider>().bind(mesh);
			engine.addEntity(entity.get());
			entities.push_back(std::move(entity));
		}
		const auto built = Clock::now();
		const auto services = spk::services(&engine);
		ASSERT_EQ(services->colliders->count(), count);
		std::vector<double> samples;
		for (int repeat = 0; repeat < 5; ++repeat)
		{
			const auto queryStart = Clock::now();
			std::size_t hits = 0;
			for (std::size_t i = 0; i < count; ++i)
			{
				const spk::Geometry::Ray ray({static_cast<float>(i * 3), 0, 2}, {0, 0, -1}, 4);
				hits += services->raycast->any(ray) ? 1u : 0u;
			}
			const auto queryEnd = Clock::now();
			EXPECT_EQ(hits, count);
			samples.push_back(std::chrono::duration<double, std::milli>(queryEnd - queryStart).count());
		}
		std::ranges::sort(samples);
		std::cout << "[Mesh-only benchmark] scenario=sparse_raycasts colliders=" << count << " triangles_per_mesh=" << mesh.indexCount() / 3 << " build_ms=" << std::chrono::duration<double, std::milli>(built - start).count() << " median_ms=" << samples[samples.size() / 2] << '\n';
	}
}
