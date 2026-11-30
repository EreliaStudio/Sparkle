#include <gtest/gtest.h>

#include <future>
#include <random>
#include <utility>
#include <vector>

#include "geometry/triangle_mesh_index.hpp"

namespace
{
	using namespace spk::Geometry;

	spk::TriangleMesh makeGrid(unsigned side)
	{
		spk::TriangleMesh::Builder builder;
		for (unsigned y = 0; y < side; ++y)
		{
			for (unsigned x = 0; x < side; ++x)
			{
				const float px = static_cast<float>(x) * 2.0f;
				const float py = static_cast<float>(y) * 2.0f;
				const auto a = builder.addVertex({px, py, 0});
				const auto b = builder.addVertex({px + 1, py, 0});
				const auto c = builder.addVertex({px, py + 1, 0});
				builder.addTriangle(a, b, c);
			}
		}
		return std::move(builder).build();
	}
}

TEST(TriangleMeshIndexTest, MeshStorageAndCandidateIdentityArePreserved)
{
	const auto mesh = makeGrid(32);
	const TriangleMeshIndex index(mesh);
	EXPECT_EQ(index.mesh().vertices().data(), mesh.vertices().data());
	EXPECT_EQ(index.mesh().indices().data(), mesh.indices().data());
	EXPECT_EQ(index.triangleCount(), 1024u);
	EXPECT_GT(index.nodeCount(), 1u);
	std::vector<std::size_t> candidates;
	index.candidateTriangles({{0.1, 0.1, -1}, {0.5, 0.5, 1}}, candidates);
	ASSERT_EQ(candidates.size(), 1u);
	EXPECT_EQ(candidates[0], 0u);
	const auto hit = index.raycast(Ray({0.25, 0.25, 2}, {0, 0, -1}, 4));
	ASSERT_TRUE(hit.complete);
	ASSERT_TRUE(hit.triangle);
	EXPECT_EQ(*hit.triangle, 0u);
	EXPECT_EQ(hit.intersection.distance, 2.0);
	EXPECT_LT(hit.testedTriangles, index.triangleCount());
	EXPECT_LT(hit.visitedNodes, index.nodeCount());
}

TEST(TriangleMeshIndexTest, SeededRaysMatchExhaustiveReference)
{
	const auto mesh = makeGrid(16);
	const TriangleMeshIndex index(mesh);
	std::mt19937 random(31677);
	std::uniform_real_distribution<double> position(-1.0, 33.0);
	for (int trial = 0; trial < 400; ++trial)
	{
		const Ray ray({position(random), position(random), 3}, {0, 0, -1}, 6);
		std::optional<std::size_t> expected;
		for (std::size_t i = 0; i < index.triangleCount(); ++i)
		{
			const auto candidate = RayIntersectionAlgorithm::intersect(ray, index.triangle(i));
			if (candidate.status == RayIntersection::Status::Hit)
			{
				expected = i;
				break;
			}
		}
		const auto actual = index.raycast(ray);
		EXPECT_TRUE(actual.complete);
		EXPECT_EQ(actual.triangle, expected);
	}
}

TEST(TriangleMeshIndexTest, ConcurrentReadersAndEmptyMesh)
{
	const TriangleMeshIndex index(makeGrid(8));
	auto first = std::async(std::launch::async, [&index] {
		return index.raycast(Ray({0.25, 0.25, 1}, {0, 0, -1}, 2));
	});
	auto second = std::async(std::launch::async, [&index] {
		return index.raycast(Ray({2.25, 0.25, 1}, {0, 0, -1}, 2));
	});
	EXPECT_EQ(first.get().triangle, std::optional<std::size_t>{0});
	EXPECT_EQ(second.get().triangle, std::optional<std::size_t>{1});
	const TriangleMeshIndex empty(spk::TriangleMesh{});
	EXPECT_FALSE(empty.raycast(Ray({}, {0, 1, 0}, 1)).triangle);
}
