#include <gtest/gtest.h>

#include <limits>
#include <random>
#include <set>
#include <utility>

#include "geometry/mesh_bvh.hpp"
#include "geometry/geometric_mesh.hpp"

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
	const Mesh empty(spk::Geometry::Mesh{});
	EXPECT_EQ(empty.triangleCount(), 0u);
	EXPECT_FALSE(empty.hasHierarchy());
	EXPECT_TRUE(collect(empty, {{0, 0, 0}, {1, 1, 1}}).empty());

	const Mesh small(makeTriangles(8));
	EXPECT_FALSE(small.hasHierarchy());
	EXPECT_EQ(small.accelerationBytes(), 0u);

	const Mesh large(makeTriangles(64));
	EXPECT_TRUE(large.hasHierarchy());
	EXPECT_GT(large.accelerationBytes(), 0u);
}

TEST(MeshBVHTest, TraversalMatchesIndependentGridOracle)
{
	const auto source = makeTriangles(1024);
	const Mesh direct(source, Mesh::Traversal::Direct);
	const Mesh tree(source, Mesh::Traversal::Hierarchy);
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
		const Mesh mesh(makeTriangles(128), mode);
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

TEST(MeshBVHTest, RejectsMalformedGeometry)
{
	spk::Geometry::Mesh::Builder incomplete;
	const auto a = incomplete.addVertex({0, 0, 0});
	incomplete.addIndex(a);
	EXPECT_THROW((void)Mesh(std::move(incomplete).build()), std::invalid_argument);

	spk::Geometry::Mesh::Builder invalid;
	const auto b = invalid.addVertex({(std::numeric_limits<float>::infinity)(), 0, 0});
	invalid.addTriangle(b, b, b);
	EXPECT_THROW((void)Mesh(std::move(invalid).build()), std::invalid_argument);
}

TEST(MeshBVHTest, RetainsSharedGeometry)
{
	const auto source = makeTriangles(128);
	const Mesh indexed(source, Mesh::Traversal::Hierarchy);
	EXPECT_EQ(indexed.mesh().identifier(), source.identifier());
	EXPECT_EQ(&indexed.mesh().content(), &source.content());
	EXPECT_EQ(indexed.triangleCount(), 128u);
	EXPECT_EQ(collect(indexed, {{4, 0, 0}, {5, 1, 0}}), (std::set<std::size_t>{2}));
}

TEST(MeshBVHTest, CopiesRetainImmutableIndexAcrossMeshReplacement)
{
	auto source = makeTriangles(128);
	Mesh indexed(source, Mesh::Traversal::Hierarchy);
	const auto copy = indexed;
	EXPECT_EQ(&indexed.mesh(), &copy.mesh());
	EXPECT_EQ(&indexed.boundingBox(), &copy.boundingBox());
	const auto *vertices = copy.mesh().vertices().data();
	const auto oldIdentifier = copy.mesh().identifier();
	source = makeTriangles(8);
	indexed = Mesh(source);
	EXPECT_EQ(copy.mesh().identifier(), oldIdentifier);
	EXPECT_EQ(copy.mesh().vertices().data(), vertices);
	EXPECT_EQ(copy.triangleCount(), 128u);
	EXPECT_EQ(indexed.triangleCount(), 8u);
	EXPECT_NE(indexed.mesh().identifier(), oldIdentifier);
	EXPECT_EQ(collect(copy, {{4, 0, 0}, {5, 1, 0}}), (std::set<std::size_t>{2}));
}
