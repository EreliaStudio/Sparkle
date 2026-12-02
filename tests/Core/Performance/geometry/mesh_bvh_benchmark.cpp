#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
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
