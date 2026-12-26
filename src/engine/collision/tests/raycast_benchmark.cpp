#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <vector>

#include "../../../../tests/common/collision/mesh_fixtures.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"

namespace
{
	using Clock = std::chrono::steady_clock;

	void measureScene(int count, int queries, bool dense)
	{
		spk::Simulation engine;
		const auto raycastService = spk::services(&engine)->raycast;
		std::vector<std::unique_ptr<spk::Entity3D>> bodies;
		for (int i = 0; i < count; ++i)
		{
			auto body = std::make_unique<spk::Entity3D>("raycast benchmark");
			sparkle_test::collision::addMesh(*body, sparkle_test::collision::Box{});
			body->transform().place(dense ? spk::Vector3{0, 0, -2.0f * (i + 1)} : spk::Vector3{2.0f * (i % 100), 2.0f * (i / 100), -5});
			engine.addEntity(body.get());
			bodies.push_back(std::move(body));
		}
		double checksum = 0;
		std::size_t hits = 0;
		const auto start = Clock::now();
		for (int i = 0; i < queries; ++i)
		{
			const int index = i % count;
			const spk::Vector3 origin = dense ? spk::Vector3{} : spk::Vector3{2.0f * (index % 100), 2.0f * (index / 100), 0};
			const spk::Geometry::Ray ray(origin, {0, 0, -1}, dense ? 2.0 * count + 1 : 10);
			const auto hit = raycastService->cast(ray);
			if (hit)
			{
				++hits;
				checksum += hit->distance;
			}
		}
		const double elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
		std::cout << "[Raycast scene] leaves=" << count << " dense=" << dense << " us/query=" << elapsed / queries << " checksum=" << checksum << '\n';
		EXPECT_EQ(hits, static_cast<std::size_t>(queries));
		EXPECT_NEAR(checksum, queries * (dense ? 1.5 : 4.5), 1e-6);
	}

	double measureMesh(int triangles, int queries)
	{
		spk::Geometry::Mesh::Builder builder;
		builder.reserve(3 * triangles, 3 * triangles);
		for (int i = 0; i < triangles; ++i)
		{
			const float x = 3.0f * (i % 1000);
			const float y = 3.0f * (i / 1000);
			const auto a = builder.addVertex({x, y, -5});
			const auto b = builder.addVertex({x + 1, y, -5});
			const auto c = builder.addVertex({x, y + 1, -5});
			builder.addTriangle(a, b, c);
		}
		spk::Simulation engine;
		const auto raycastService = spk::services(&engine)->raycast;
		spk::Entity3D entity("mesh benchmark");
		auto &collider = entity.addComponent<spk::MeshCollider>();
		collider.bind(std::move(builder).build());
		engine.addEntity(&entity);
		std::size_t hits = 0;
		const auto start = Clock::now();
		for (int i = 0; i < queries; ++i)
		{
			const int index = (i * 97) % triangles;
			const float x = 3.0f * (index % 1000) + 0.25f;
			const float y = 3.0f * (index / 1000) + 0.25f;
			const auto hit = raycastService->cast(spk::Geometry::Ray({x, y, 0}, {0, 0, -1}, 10));
			if (hit && hit->distance == 5)
			{
				++hits;
			}
		}
		const double elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
		std::cout << "[Raycast mesh] triangles=" << triangles << " us/query=" << elapsed / queries << " hits=" << hits << '\n';
		EXPECT_EQ(hits, static_cast<std::size_t>(queries));
		return elapsed / 1000000.0;
	}
}

TEST(RaycastBenchmark, SparseSceneScaling)
{
	for (int count : {1000, 10000})
	{
		measureScene(count, 1000, false);
	}
}

TEST(RaycastBenchmark, DenseSceneNearest)
{
	measureScene(1000, 100, true);
}

TEST(RaycastBenchmark, TriangleMeshScaling)
{
	for (int count : {1000, 10000, 100000})
	{
		measureMesh(count, 1000);
	}
}

TEST(RaycastBenchmark, SparsePerformanceRegression)
{
	// Broad initial safety ceiling, not a calibrated latency target.
	EXPECT_LT(measureMesh(10000, 2000), 15.0);
}
