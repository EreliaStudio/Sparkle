#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <stdexcept>
#include <utility>

#include "core/geometry/primitive_mesh.hpp"

namespace
{
	using namespace spk;
	using Geometry::Mesh;

	void checkSurface(const Mesh &mesh, const Vector3 &center, float halfSegmentLength = 0)
	{
		const auto vertices = mesh.vertices();
		const auto indices = mesh.indices();
		ASSERT_FALSE(vertices.empty());
		ASSERT_EQ(indices.size() % 3, 0u);
		std::map<std::pair<Mesh::Index, Mesh::Index>, std::pair<int, int>> edges;
		for (std::size_t i = 0; i < indices.size(); i += 3)
		{
			const auto a = indices[i], b = indices[i + 1], c = indices[i + 2];
			ASSERT_LT(a, vertices.size());
			ASSERT_LT(b, vertices.size());
			ASSERT_LT(c, vertices.size());
			const auto normal = (vertices[b] - vertices[a]).cross(vertices[c] - vertices[a]);
			EXPECT_GT(normal.length(), 0);
			const auto relative = (vertices[a] + vertices[b] + vertices[c]) / Vector3{3, 3, 3} - center;
			const auto axis = Vector3{0, std::clamp(relative.y, -halfSegmentLength, halfSegmentLength), 0};
			EXPECT_GT(normal.dot(relative - axis), 0);
			for (const auto &edge : {std::pair{a, b}, std::pair{b, c}, std::pair{c, a}})
			{
				auto &count = edges[std::minmax(edge.first, edge.second)];
				++count.first;
				count.second += edge.first < edge.second ? 1 : -1;
			}
		}
		for (const auto &[edge, counts] : edges)
		{
			EXPECT_EQ(counts.first, 2);
			EXPECT_EQ(counts.second, 0);
		}
	}

	double radialDeficit(const Mesh &mesh)
	{
		const auto v = mesh.vertices();
		const auto indices = mesh.indices();
		double result = 0;
		for (std::size_t i = 0; i < indices.size(); i += 3)
		{
			const auto centroid = (v[indices[i]] + v[indices[i + 1]] + v[indices[i + 2]]) / Vector3{3, 3, 3};
			result = (std::max)(result, 1.0 - static_cast<double>(centroid.length()));
		}
		return result;
	}
}

TEST(PrimitiveGeometryMeshTest, BoxHasEightSharedVerticesAndTwelveOutwardTriangles)
{
	const auto mesh = Geometry::Primitives::box({1, 2, 3}, {2, 4, 6});
	EXPECT_EQ(mesh.vertexCount(), 8u);
	EXPECT_EQ(mesh.indexCount(), 36u);
	EXPECT_EQ(mesh.bounds(), (Geometry::AxisAlignedBox{{0, 0, 0}, {2, 4, 6}}));
	checkSurface(mesh, {1, 2, 3});
}

TEST(PrimitiveGeometryMeshTest, CurvedMeshesAreClosedAndResolutionIsExplicit)
{
	for (const int segments : {4, 8, 32})
	{
		for (const int rings : {1, 3, 8})
		{
			SCOPED_TRACE(segments);
			SCOPED_TRACE(rings);
			const auto sphere = Geometry::Primitives::sphere({}, 1, segments, rings);
			const auto capsule = Geometry::Primitives::capsule({}, 1, 2, segments, rings);
			EXPECT_EQ(sphere.indexCount(), static_cast<std::size_t>(6 * segments * (2 * rings - 1)));
			EXPECT_EQ(capsule.indexCount(), static_cast<std::size_t>(12 * segments * rings));
			checkSurface(sphere, {});
			checkSurface(capsule, {}, 2);
			EXPECT_FLOAT_EQ(capsule.bounds().minimum.y, -3);
			EXPECT_FLOAT_EQ(capsule.bounds().maximum.y, 3);
		}
	}
	EXPECT_GT(radialDeficit(Geometry::Primitives::sphere({}, 1, 8, 2)), radialDeficit(Geometry::Primitives::sphere({}, 1, 32, 8)));
}

TEST(PrimitiveGeometryMeshTest, CardinalVerticesAreExact)
{
	const Vector3 center{5, 2, 3};
	for (const int segments : {4, 8, 32})
	{
		const auto mesh = Geometry::Primitives::sphere(center, 0.5f, segments, 2);
		for (const auto &offset : {Vector3{0.5f, 0, 0}, Vector3{-0.5f, 0, 0}, Vector3{0, 0.5f, 0}, Vector3{0, -0.5f, 0}, Vector3{0, 0, 0.5f}, Vector3{0, 0, -0.5f}})
		{
			EXPECT_NE(std::ranges::find(mesh.vertices(), center + offset), mesh.vertices().end());
		}
	}
}

TEST(PrimitiveGeometryMeshTest, ZeroSegmentCapsuleMatchesSphere)
{
	const auto sphere = Geometry::Primitives::sphere({}, 1, 8, 3);
	const auto capsule = Geometry::Primitives::capsule({}, 1, 0, 8, 3);
	EXPECT_TRUE(std::ranges::equal(sphere.vertices(), capsule.vertices()));
	EXPECT_TRUE(std::ranges::equal(sphere.indices(), capsule.indices()));
}

TEST(PrimitiveGeometryMeshTest, InvalidOrCollapsedDimensionsAreRejected)
{
	EXPECT_THROW((void)Geometry::Primitives::cube({}, 0), std::invalid_argument);
	EXPECT_THROW((void)Geometry::Primitives::sphere({}, 1, 2, 1), std::invalid_argument);
	EXPECT_THROW((void)Geometry::Primitives::sphere({}, 1, 8, 0), std::invalid_argument);
	EXPECT_THROW((void)Geometry::Primitives::capsule({}, 1, -1), std::invalid_argument);
	EXPECT_THROW((void)Geometry::Primitives::cube({1e20f, 1e20f, 1e20f}, 1), std::invalid_argument);
}
