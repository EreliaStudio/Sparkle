#include <gtest/gtest.h>

#include <chrono>
#include <iostream>

#include "geometry/primitive_mesh.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/collision/spatial_query_services.hpp"
#include "simulation/services.hpp"
#include "simulation/simulation.hpp"

TEST(MeshBoundsBenchmark, RecomputeWorldBounds)
{
	const spk::Geometry::Mesh meshes[] = {spk::Geometry::Primitives::cube({}, 1), spk::Geometry::Primitives::sphere({}, 1), spk::Geometry::Primitives::capsule({}, 1, 2)};
	for (const auto &mesh : meshes)
	{
		spk::Simulation engine;
		spk::Entity3D entity("benchmark entity");
		auto &collider = entity.addComponent<spk::MeshCollider>();
		collider.bind(mesh);
		entity.transform().rescale({2, 3, 4});
		entity.transform().setEulerRotation({17, 31, 53});
		engine.addEntity(&entity);
		ASSERT_EQ(spk::services(&engine)->colliders->count(), 1u);
		constexpr int count = 100000;
		double checksum = 0;
		const auto start = std::chrono::steady_clock::now();
		for (int i = 0; i < count; ++i)
		{
			entity.transform().place({static_cast<float>(i % 7), 0, 0});
			checksum += collider.boundingBox().maximum.x;
		}
		const double elapsed = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
		std::cout << "[Mesh bounds] triangles=" << mesh.indexCount() / 3 << " ns/op=" << elapsed / count << " total_ms=" << elapsed / 1e6 << " checksum=" << checksum << '\n';
		EXPECT_GT(checksum, 0);
		EXPECT_TRUE(collider.boundingBox().isValid());
	}
}
