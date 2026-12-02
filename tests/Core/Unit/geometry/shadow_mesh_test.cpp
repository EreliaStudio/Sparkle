#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>

#include "exception.hpp"
#include "geometry/geometric_mesh.hpp"
#include "geometry/shadow_mesh.hpp"
#include "mesh_test_utils.hpp"

namespace
{
	using sparkle_test::makeSourceMesh;
	using spk::Geometry::Mesh;
	static_assert(std::is_same_v<spk::ShadowMap::Mesh, Mesh>);

	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();
}

TEST(GeometryMeshTest, FromGenericVerticesPreservesWindingIndicesAndSharedVertices)
{
	const auto source = makeSourceMesh();
	const auto shadow = Mesh::from(source, [](const spk::Texture3DVertex &vertex) {
		return vertex.position;
	});

	EXPECT_EQ(shadow.vertexCount(), 4u);
	EXPECT_EQ(shadow.indexCount(), 6u);
	EXPECT_EQ(shadow.vertexBuffer().size(), shadow.vertexCount() * sizeof(spk::Vector3));
	const auto positions = shadow.vertices();
	EXPECT_EQ(positions[2], (spk::Vector3{1.0f, 1.0f, 0.0f}));
	const auto indices = shadow.indices();
	const auto original = source.indices();
	for (std::size_t i = 0; i < indices.size(); ++i)
	{
		EXPECT_EQ(indices[i], original[i]);
	}
	EXPECT_EQ(indices[0], 0u);
	EXPECT_EQ(indices[1], 2u);
	EXPECT_EQ(indices[2], 1u);
	EXPECT_EQ(indices[3], 0u);
	EXPECT_EQ(indices[4], 3u);
	EXPECT_EQ(indices[5], 2u);
}

TEST(GeometryMeshTest, RejectsIncompleteTrianglesInvalidIndicesAndNonFiniteCoordinates)
{
	const auto extractor = [](const spk::Texture3DVertex &vertex) {
		return vertex.position;
	};

	spk::TextureMesh3D::Builder incompleteBuilder;
	(void)incompleteBuilder.addVertex({{1.0f, 2.0f, 3.0f}, {}, {}});
	incompleteBuilder.addIndex(0);
	auto incomplete = std::move(incompleteBuilder).build();
	EXPECT_THROW((void)Mesh::from(incomplete, extractor), spk::Exception);

	// Simulate malformed external mesh data without mutating an immutable mesh.
	class MalformedMesh : public spk::Mesh<spk::Texture3DVertex>
	{
	public:
		explicit MalformedMesh(const spk::TextureMesh3D &source)
		{
			spk::ByteStream::Writer indices;
			indices.append(source.indices().data(), source.indices().size_bytes());
			const std::uint32_t invalid = 100u;
			indices.edit(2 * sizeof(invalid), &invalid, sizeof(invalid));
			_attachContent(std::make_shared<const spk::MeshData>(source.vertexBuffer(), std::move(indices).build()));
		}
	};
	const MalformedMesh invalidIndex(makeSourceMesh());
	EXPECT_THROW((void)Mesh::from(invalidIndex, extractor), spk::Exception);

	for (float value : {NaN, Infinity, -Infinity})
	{
		spk::TextureMesh3D::Builder invalidVertexBuilder;
		(void)invalidVertexBuilder.addVertex({{value, 0.0f, 0.0f}, {}, {}});
		auto invalidVertex = std::move(invalidVertexBuilder).build();
		// Even an unindexed mesh must not silently accept non-finite positions.
		EXPECT_THROW((void)Mesh::from(invalidVertex, extractor), spk::Exception);
	}
}

TEST(GeometryMeshTest, EmptyMeshIsAllowedAndCopiesKeepImmutableContentAlive)
{
	const spk::TextureMesh3D neverBuilt;
	const auto empty = Mesh::from(neverBuilt, [](const spk::Texture3DVertex &v) {
		return v.position;
	});
	EXPECT_TRUE(empty.empty());
	EXPECT_EQ(empty.indexCount(), 0u);

	Mesh retained;
	{
		const auto source = makeSourceMesh();
		retained = Mesh::from(source, [](const spk::Texture3DVertex &v) {
			return v.position;
		});
	}
	Mesh copy = retained;
	EXPECT_EQ(std::addressof(copy.content()), std::addressof(retained.content()));
	EXPECT_EQ(copy.vertices()[1], (spk::Vector3{1.0f, 0.0f, 0.0f}));
}

TEST(GeometryMeshTest, BoundsUseSharedAxisAlignedBox)
{
	Mesh::Builder builder;
	const auto a = builder.addVertex({-1, 0, 3});
	const auto b = builder.addVertex({2, 1, 0});
	const auto c = builder.addVertex({0, -2, 1});
	builder.addTriangle(a, b, c);
	const auto mesh = std::move(builder).build();
	const auto copy = mesh;
	static_assert(std::is_same_v<decltype(mesh.bounds()), const spk::Geometry::AxisAlignedBox &>);
	EXPECT_EQ(mesh.bounds(), (spk::Geometry::AxisAlignedBox{{-1, -2, 0}, {2, 1, 3}}));
	EXPECT_EQ(&mesh.bounds(), &copy.bounds());
	EXPECT_EQ(Mesh{}.bounds(), spk::Geometry::AxisAlignedBox{});
}

TEST(GeometryMeshTest, BuilderRejectsNonFiniteUnreferencedVertices)
{
	Mesh::Builder builder;
	(void)builder.addVertex({NaN, 0, 0});
	EXPECT_THROW((void)std::move(builder).build(), spk::Exception);
}
