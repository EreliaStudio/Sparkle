#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <numeric>
#include <utility>
#include <vector>

#include "geometry/geometric_mesh.hpp"
#include "geometry/mesh_bvh.hpp"

TEST(BVHBenchmark, MeshBVHTraversalCrossover)
{
	using Mesh = spk::Geometry::MeshBVH;
	using Box = spk::Geometry::AxisAlignedBox;
	using Clock = std::chrono::steady_clock;

	for (const std::size_t count : {8u, 16u, 32u, 64u, 128u, 256u, 1024u})
	{
		spk::Geometry::Mesh::Builder builder;
		for (std::size_t i = 0; i < count; ++i)
		{
			const float x = static_cast<float>(i % 32) * 2;
			const float y = static_cast<float>(i / 32) * 2;
			const auto a = builder.addVertex({x, y, 0});
			const auto b = builder.addVertex({x + 1, y, 0});
			const auto c = builder.addVertex({x, y + 1, 0});
			builder.addTriangle(a, b, c);
		}
		const auto source = std::move(builder).build();
		std::vector<Box> queries;
		for (std::size_t i = 0; i < 4096; ++i)
		{
			const auto index = i % count;
			const float x = static_cast<float>(index % 32) * 2;
			const float y = static_cast<float>(index / 32) * 2;
			queries.push_back({{x - 0.25f, y - 0.25f, -1}, {x + 0.75f, y + 0.75f, 1}});
		}
		std::size_t expected = 0;
		for (const auto mode : {Mesh::Traversal::Direct, Mesh::Traversal::Hierarchy})
		{
			const auto buildStart = Clock::now();
			Mesh::Builder indexBuilder;
			indexBuilder.setMesh(source);
			indexBuilder.setTraversal(mode);
			const auto mesh = std::move(indexBuilder).build();
			const double buildNs = std::chrono::duration<double, std::nano>(Clock::now() - buildStart).count();
			std::size_t hits = 0;
			const auto queryStart = Clock::now();
			for (const auto &query : queries)
			{
				mesh.query(query, [&](std::size_t, const Mesh::Triangle &) {
					++hits;
					return true;
				});
			}
			const double queryNs = std::chrono::duration<double, std::nano>(Clock::now() - queryStart).count() / queries.size();
			if (mode == Mesh::Traversal::Direct)
			{
				expected = hits;
			}
			EXPECT_EQ(hits, expected);
			EXPECT_EQ(hits, queries.size());
			std::cout << "[MeshBVH benchmark] triangles=" << count
					  << " mode=" << (mesh.hasHierarchy() ? "hierarchy" : "direct")
					  << " build_ns=" << buildNs << " query_ns=" << queryNs
					  << " acceleration_bytes=" << mesh.accelerationBytes() << " hits=" << hits << '\n';
		}
	}
}

TEST(BVHBenchmark, MeshBVHLeafCapacity)
{
	using Mesh = spk::Geometry::MeshBVH;
	using Clock = std::chrono::steady_clock;
	spk::Geometry::Mesh::Builder builder;
	for (std::size_t i = 0; i < 4096; ++i)
	{
		const float x = static_cast<float>(i % 64) * 2;
		const float y = static_cast<float>(i / 64) * 2;
		const auto a = builder.addVertex({x, y, 0});
		const auto b = builder.addVertex({x + 1, y, 0});
		const auto c = builder.addVertex({x, y + 1, 0});
		builder.addTriangle(a, b, c);
	}
	const auto source = std::move(builder).build();
	for (const std::size_t capacity : {2u, 4u, 8u, 16u, 32u})
	{
		Mesh::Builder indexBuilder;
		indexBuilder.setMesh(source);
		indexBuilder.setTraversal(Mesh::Traversal::Hierarchy);
		indexBuilder.setTrianglePerLeaf(capacity);
		const auto start = Clock::now();
		const auto mesh = std::move(indexBuilder).build();
		const double buildNs = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
		std::size_t hits = 0;
		const auto queryStart = Clock::now();
		for (std::size_t i = 0; i < 4096; ++i)
		{
			const float x = static_cast<float>(i % 64) * 2;
			const float y = static_cast<float>(i / 64) * 2;
			mesh.query({{x, y, -1}, {x + 1, y + 1, 1}}, [&](std::size_t, const Mesh::Triangle &) {
				++hits;
				return true;
			});
		}
		const double queryNs = std::chrono::duration<double, std::nano>(Clock::now() - queryStart).count() / 4096;
		EXPECT_EQ(hits, 4096u);
		std::cout << "[MeshBVH leaf benchmark] capacity=" << capacity << " build_ns=" << buildNs << " query_ns=" << queryNs
				  << " acceleration_bytes=" << mesh.accelerationBytes() << '\n';
	}
}

namespace
{
	using Index = spk::Geometry::MeshBVH;
	using Box = spk::Geometry::AxisAlignedBox;
	using Clock = std::chrono::steady_clock;

	struct MeshStressBudget
	{
		std::size_t triangles;
		double buildNs;
		double localNs;
		double missNs;
		double firstNs;
		double fullNs;
	};

	constexpr std::array MeshStressBudgets{
		MeshStressBudget{1000, 3000000, 1500, 1000, 1500, 150000},
		MeshStressBudget{10000, 25000000, 2000, 1500, 2000, 1500000},
		MeshStressBudget{100000, 250000000, 3000, 2500, 3000, 15000000},
	};

	spk::Geometry::Mesh stressGeometry(std::size_t count, bool dense)
	{
		spk::Geometry::Mesh::Builder builder;
		builder.reserve(count * 3, count * 3);
		for (std::size_t i = 0; i < count; ++i)
		{
			const float x = dense ? 0.0f : static_cast<float>(i % 512) * 2;
			const float y = dense ? 0.0f : static_cast<float>(i / 512) * 2;
			const auto a = builder.addVertex({x, y, 0});
			const auto b = builder.addVertex({x + 1, y, 0});
			const auto c = builder.addVertex({x, y + 1, 0});
			builder.addTriangle(a, b, c);
		}
		return std::move(builder).build();
	}

	template <typename TOperation>
	void measureMeshStress(const char *operation, std::size_t count, std::size_t operations, double limit, TOperation &&run)
	{
		SCOPED_TRACE(operation);
		SCOPED_TRACE(count);
		constexpr std::size_t BatchCount = 12;
		std::array<double, BatchCount> times{};
		run(operations);
		for (auto &time : times)
		{
			const auto start = Clock::now();
			run(operations);
			time = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / static_cast<double>(operations);
		}
		const auto mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
		std::sort(times.begin(), times.end());
		const auto p95 = times.back();
		std::cout << "[MeshBVH stress] operation=" << operation << " triangles=" << count << " mean_ns=" << mean
				  << " p95_batch_ns=" << p95 << " budget_ns=" << limit << '\n';
		EXPECT_LE(mean, limit);
		EXPECT_LE(p95, 2 * limit);
	}

	void runMeshStress(const MeshStressBudget &budget, bool dense)
	{
		const auto source = stressGeometry(budget.triangles, dense);
		const auto build = [&] {
			Index::Builder builder;
			builder.setMesh(source);
			builder.setTraversal(Index::Traversal::Hierarchy);
			return std::move(builder).build();
		};
		const auto index = build();
		const Box full = index.boundingBox();
		ASSERT_TRUE(index.hasHierarchy());
		std::cout << "[MeshBVH stress memory] triangles=" << budget.triangles << " dense=" << dense
				  << " acceleration_bytes=" << index.accelerationBytes() << '\n';
		measureMeshStress(dense ? "dense_build" : "build", budget.triangles, 1, budget.buildNs, [&](std::size_t) {
			const auto result = build();
			EXPECT_EQ(result.triangleCount(), budget.triangles);
		});
		constexpr std::size_t QueryCount = 4096;
		std::array<Box, QueryCount> local{};
		std::array<Box, QueryCount> interiorMiss{};
		for (std::size_t i = 0; i < QueryCount; ++i)
		{
			const auto id = (i * 7919) % budget.triangles;
			const float x = static_cast<float>(id % 512) * 2;
			const float y = static_cast<float>(id / 512) * 2;
			local[i] = {{x, y, -1}, {x + 1, y + 1, 1}};
			interiorMiss[i] = {{x + 1.25f, y, -1}, {x + 1.75f, y + 1, 1}};
		}
		const auto outside = Box{{-4, -4, -1}, {-2, -2, 1}};
		if (!dense)
		{
			measureMeshStress("local_hit", budget.triangles, QueryCount, budget.localNs, [&](std::size_t n) {
				std::size_t hits = 0;
				for (std::size_t i = 0; i < n; ++i)
				{
					index.query(local[i], [&](std::size_t, const Index::Triangle &) {
						++hits;
						return true;
					});
				}
				EXPECT_EQ(hits, n);
			});
			measureMeshStress("interior_miss", budget.triangles, QueryCount, budget.missNs, [&](std::size_t n) {
				std::size_t hits = 0;
				for (std::size_t i = 0; i < n; ++i)
				{
					index.query(interiorMiss[i], [&](std::size_t, const Index::Triangle &) {
						++hits;
						return true;
					});
				}
				EXPECT_EQ(hits, 0u);
			});
		}
		measureMeshStress("outside_miss", budget.triangles, QueryCount, 500, [&](std::size_t n) {
			std::size_t hits = 0;
			for (std::size_t i = 0; i < n; ++i)
			{
				index.query(outside, [&](std::size_t, const Index::Triangle &) {
					++hits;
					return true;
				});
			}
			EXPECT_EQ(hits, 0u);
		});
		measureMeshStress(dense ? "dense_first_hit" : "first_hit", budget.triangles, QueryCount, budget.firstNs, [&](std::size_t n) {
			std::size_t hits = 0;
			std::size_t stopped = 0;
			for (std::size_t i = 0; i < n; ++i)
			{
				stopped += !index.query(dense ? full : local[i], [&](std::size_t, const Index::Triangle &) {
					++hits;
					return false;
				});
			}
			EXPECT_EQ(hits, n);
			EXPECT_EQ(stopped, n);
		});
		measureMeshStress(dense ? "dense_full_scan" : "full_scan", budget.triangles, 4, budget.fullNs, [&](std::size_t n) {
			std::size_t hits = 0;
			for (std::size_t i = 0; i < n; ++i)
			{
				index.query(full, [&](std::size_t, const Index::Triangle &) {
					++hits;
					return true;
				});
			}
			EXPECT_EQ(hits, n * budget.triangles);
		});
	}
}

TEST(BVHBenchmark, MeshBVHStress1000)
{
	runMeshStress(MeshStressBudgets[0], false);
}

TEST(BVHBenchmark, MeshBVHStress10000)
{
	runMeshStress(MeshStressBudgets[1], false);
}

TEST(BVHBenchmark, MeshBVHStress100000)
{
	runMeshStress(MeshStressBudgets[2], false);
}

TEST(BVHBenchmark, MeshBVHDenseStress100000)
{
	runMeshStress(MeshStressBudgets[2], true);
}
