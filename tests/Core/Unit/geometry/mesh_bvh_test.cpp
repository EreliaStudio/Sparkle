#include <gtest/gtest.h>

#include <limits>
#include <random>
#include <set>
#include <utility>

#include "geometry/geometric_mesh.hpp"
#include "geometry/mesh_bvh.hpp"

namespace
{
	using Mesh = spk::Geometry::MeshBVH;
	using Box = spk::Geometry::AxisAlignedBox;

	spk::Geometry::Mesh makeTriangles(std::size_t count)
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
		return std::move(builder).build();
	}

	Mesh buildIndex(const spk::Geometry::Mesh &mesh, Mesh::Traversal traversal = Mesh::Traversal::Automatic)
	{
		Mesh::Builder builder;
		builder.setMesh(mesh);
		builder.setTraversal(traversal);
		return std::move(builder).build();
	}

	std::set<std::size_t> collect(const Mesh &mesh, const Box &bounds)
	{
		std::set<std::size_t> result;
		EXPECT_TRUE(mesh.query(bounds, [&](std::size_t index, const Mesh::Triangle &) {
			EXPECT_TRUE(result.insert(index).second);
			return true;
		}));
		return result;
	}
}

TEST(MeshBVHTest, EmptyAndSmallMeshesDoNotAllocateHierarchy)
{
	const auto empty = buildIndex(spk::Geometry::Mesh{});
	EXPECT_EQ(empty.triangleCount(), 0u);
	EXPECT_FALSE(empty.hasHierarchy());
	EXPECT_TRUE(collect(empty, {{0, 0, 0}, {1, 1, 1}}).empty());

	const auto small = buildIndex(makeTriangles(8));
	EXPECT_FALSE(small.hasHierarchy());
	EXPECT_EQ(small.accelerationBytes(), 0u);

	const auto large = buildIndex(makeTriangles(64));
	EXPECT_TRUE(large.hasHierarchy());
	EXPECT_GT(large.accelerationBytes(), 0u);
}

TEST(MeshBVHTest, TraversalMatchesIndependentGridOracle)
{
	const auto source = makeTriangles(1024);
	const auto direct = buildIndex(source, Mesh::Traversal::Direct);
	const auto tree = buildIndex(source, Mesh::Traversal::Hierarchy);
	EXPECT_EQ(tree.boundingBox(), direct.boundingBox());
	std::mt19937 random(0x62A31u);
	for (int step = 0; step < 300; ++step)
	{
		const float x = static_cast<float>(random() % 80) - 8;
		const float y = static_cast<float>(random() % 80) - 8;
		const Box query{{x, y, -1}, {x + 4, y + 3, 1}};
		std::set<std::size_t> expected;
		for (std::size_t i = 0; i < 1024; ++i)
		{
			const float tx = static_cast<float>(i % 32) * 2;
			const float ty = static_cast<float>(i / 32) * 2;
			if (tx <= x + 4 && tx + 1 >= x && ty <= y + 3 && ty + 1 >= y)
			{
				expected.insert(i);
			}
		}
		EXPECT_EQ(collect(direct, query), expected);
		EXPECT_EQ(collect(tree, query), expected);
	}
}

TEST(MeshBVHTest, ClosedBoundsAndEarlyTermination)
{
	for (const auto mode : {Mesh::Traversal::Direct, Mesh::Traversal::Hierarchy})
	{
		const auto mesh = buildIndex(makeTriangles(128), mode);
		EXPECT_EQ(collect(mesh, {{1, 0, 0}, {1, 0, 0}}), (std::set<std::size_t>{0}));
		int visits = 0;
		EXPECT_FALSE(mesh.query(mesh.boundingBox(), [&](std::size_t, const Mesh::Triangle &) {
			++visits;
			return false;
		}));
		EXPECT_EQ(visits, 1);
		EXPECT_THROW(
			(void)mesh.query({{2, 0, 0}, {1, 0, 0}}, [](std::size_t, const Mesh::Triangle &) {
				return true;
			}),
			std::invalid_argument);
	}
}

TEST(MeshBVHTest, GeometryBuilderRejectsMalformedGeometry)
{
	spk::Geometry::Mesh::Builder incomplete;
	const auto a = incomplete.addVertex({0, 0, 0});
	incomplete.addIndex(a);
	EXPECT_THROW((void)std::move(incomplete).build(), spk::Exception);

	spk::Geometry::Mesh::Builder invalid;
	const auto b = invalid.addVertex({(std::numeric_limits<float>::infinity)(), 0, 0});
	invalid.addTriangle(b, b, b);
	EXPECT_THROW((void)std::move(invalid).build(), spk::Exception);
}

TEST(MeshBVHTest, RetainsSharedGeometry)
{
	const auto source = makeTriangles(128);
	const auto indexed = buildIndex(source, Mesh::Traversal::Hierarchy);
	EXPECT_EQ(indexed.mesh().identifier(), source.identifier());
	EXPECT_EQ(&indexed.mesh().content(), &source.content());
	EXPECT_EQ(indexed.triangleCount(), 128u);
	EXPECT_EQ(collect(indexed, {{4, 0, 0}, {5, 1, 0}}), (std::set<std::size_t>{2}));
}

TEST(MeshBVHTest, CopiesRetainImmutableIndexAcrossMeshReplacement)
{
	auto source = makeTriangles(128);
	auto indexed = buildIndex(source, Mesh::Traversal::Hierarchy);
	const auto copy = indexed;
	EXPECT_EQ(&indexed.mesh(), &copy.mesh());
	EXPECT_EQ(&indexed.boundingBox(), &copy.boundingBox());
	const auto *vertices = copy.mesh().vertices().data();
	const auto oldIdentifier = copy.mesh().identifier();
	source = makeTriangles(8);
	indexed = buildIndex(source);
	EXPECT_EQ(copy.mesh().identifier(), oldIdentifier);
	EXPECT_EQ(copy.mesh().vertices().data(), vertices);
	EXPECT_EQ(copy.triangleCount(), 128u);
	EXPECT_EQ(indexed.triangleCount(), 8u);
	EXPECT_NE(indexed.mesh().identifier(), oldIdentifier);
	EXPECT_EQ(collect(copy, {{4, 0, 0}, {5, 1, 0}}), (std::set<std::size_t>{2}));
}

TEST(MeshBVHTest, BuilderRequiresMeshAndIsConsumedOnSuccessfulBuild)
{
	Mesh::Builder builder;
	EXPECT_THROW((void)std::move(builder).build(), std::logic_error);
	const auto source = makeTriangles(8);
	builder.setMesh(source);
	builder.setTraversal(Mesh::Traversal::Hierarchy);
	const auto indexed = std::move(builder).build();
	EXPECT_TRUE(indexed.hasHierarchy());
	EXPECT_EQ(indexed.mesh().identifier(), source.identifier());
	EXPECT_THROW(builder.setMesh(source), std::logic_error);
	EXPECT_THROW(builder.setTraversal(Mesh::Traversal::Direct), std::logic_error);
	EXPECT_THROW(builder.setTrianglePerLeaf(4), std::logic_error);
	EXPECT_THROW((void)std::move(builder).build(), std::logic_error);
}

TEST(MeshBVHTest, BuilderCanReplaceMeshBeforeBuild)
{
	Mesh::Builder builder;
	builder.setMesh(makeTriangles(128));
	const auto source = makeTriangles(8);
	builder.setMesh(source);
	const auto indexed = std::move(builder).build();
	EXPECT_EQ(indexed.triangleCount(), 8u);
	EXPECT_EQ(indexed.mesh().identifier(), source.identifier());
	EXPECT_FALSE(indexed.hasHierarchy());
}

TEST(MeshBVHTest, ConfigurableTrianglePerLeafPreservesQueryResults)
{
	const auto source = makeTriangles(128);
	const auto direct = buildIndex(source, Mesh::Traversal::Direct);
	const auto automatic = buildIndex(source, Mesh::Traversal::Hierarchy);
	std::size_t previousBytes = (std::numeric_limits<std::size_t>::max)();
	for (const std::size_t capacity : {1u, 2u, 4u, 8u, 16u, 32u, 128u, 256u})
	{
		Mesh::Builder builder;
		builder.setMesh(source);
		builder.setTraversal(Mesh::Traversal::Hierarchy);
		builder.setTrianglePerLeaf(capacity);
		const auto tree = std::move(builder).build();
		EXPECT_TRUE(tree.hasHierarchy());
		EXPECT_LE(tree.accelerationBytes(), previousBytes);
		if (capacity == 8)
		{
			EXPECT_EQ(tree.accelerationBytes(), automatic.accelerationBytes());
		}
		previousBytes = tree.accelerationBytes();
		EXPECT_EQ(tree.boundingBox(), direct.boundingBox());
		for (int x = -1; x < 65; ++x)
		{
			const float u = static_cast<float>(x);
			const Box bounds{{u, 0, -1}, {u + 2, 5, 1}};
			EXPECT_EQ(collect(tree, bounds), collect(direct, bounds));
		}
		EXPECT_EQ(collect(tree, tree.boundingBox()), collect(direct, direct.boundingBox()));
	}
}

TEST(MeshBVHTest, ZeroTrianglePerLeafIsRejected)
{
	Mesh::Builder builder;
	EXPECT_THROW(builder.setTrianglePerLeaf(0), std::invalid_argument);
	builder.setMesh(makeTriangles(128));
	builder.setTrianglePerLeaf(4);
	const auto tree = std::move(builder).build();
	EXPECT_TRUE(tree.hasHierarchy());
}

TEST(MeshBVHTest, QueryRetainsOriginalSnapshotWhenReplacedByVisitor)
{
	for (const auto mode : {Mesh::Traversal::Direct, Mesh::Traversal::Hierarchy})
	{
		auto indexed = buildIndex(makeTriangles(128), mode);
		const auto replacement = buildIndex(makeTriangles(1));
		std::set<std::size_t> visited;
		EXPECT_TRUE(indexed.query(indexed.boundingBox(), [&](std::size_t index, const Mesh::Triangle &) {
			EXPECT_TRUE(visited.insert(index).second);
			indexed = replacement;
			return true;
		}));
		EXPECT_EQ(visited.size(), 128u);
		EXPECT_EQ(indexed.triangleCount(), 1u);
	}
}

TEST(MeshBVHTest, BoundsReuseAllGeometryVertices)
{
	spk::Geometry::Mesh::Builder builder;
	const auto a = builder.addVertex({0, 0, 0});
	const auto b = builder.addVertex({1, 0, 0});
	const auto c = builder.addVertex({0, 1, 0});
	(void)builder.addVertex({20, -3, 5});
	builder.addTriangle(a, b, c);
	const auto source = std::move(builder).build();
	const auto indexed = buildIndex(source, Mesh::Traversal::Hierarchy);
	EXPECT_EQ(&indexed.boundingBox(), &source.bounds());
	EXPECT_EQ(indexed.boundingBox(), (Box{{0, -3, 0}, {20, 1, 5}}));
	EXPECT_TRUE(collect(indexed, {{19, -4, 4}, {21, -2, 6}}).empty());
}
