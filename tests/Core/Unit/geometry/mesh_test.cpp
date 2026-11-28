#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <future>
#include <limits>
#include <type_traits>
#include <utility>

#include "geometry/color_mesh_2d.hpp"
#include "geometry/mesh.hpp"
#include "geometry/shadow_mesh.hpp"
#include "geometry/texture_mesh_2d.hpp"
#include "geometry/texture_mesh_3d.hpp"

namespace
{
	struct SimpleVertex
	{
		float x;
		float y;
	};

	class SimpleMesh final : public spk::Mesh<SimpleVertex>
	{
	public:
		class Builder final : public spk::Mesh<SimpleVertex>::Builder<SimpleMesh>
		{
		private:
			void _setupAttributes(spk::VertexLayout &buffer) override
			{
				buffer.addAttribute(0, spk::VertexLayout::Attribute::Type::Float, 2);
			}
		};
	};

	class BoundaryMesh final : public spk::Mesh<SimpleVertex>
	{
	public:
		class Builder final : public spk::Mesh<SimpleVertex>::Builder<BoundaryMesh>
		{
		private:
			void _setupAttributes(spk::VertexLayout &buffer) override
			{
				buffer.addAttribute(0, spk::VertexLayout::Attribute::Type::Float, 2);
			}

			[[nodiscard]] std::size_t _vertexCount() const override
			{
				return static_cast<std::size_t>(std::numeric_limits<Index>::max()) + 1;
			}
		};
	};

	template <typename MeshType>
	void expectStandardAttribute(
		const MeshType &mesh,
		std::size_t index,
		std::uint32_t location,
		std::uint32_t components,
		std::size_t offset)
	{
		const auto attributes = mesh.vertexLayout().attributes();
		ASSERT_GT(attributes.size(), index);
		EXPECT_EQ(attributes[index].attribute.location, location);
		EXPECT_EQ(attributes[index].attribute.type, spk::VertexLayout::Attribute::Type::Float);
		EXPECT_EQ(attributes[index].attribute.componentCount, components);
		EXPECT_EQ(attributes[index].offset, offset);
	}
}

TEST(MeshTest, DefaultMeshIsEmptyAndHasNoReadableContent)
{
	SimpleMesh mesh;
	EXPECT_TRUE(mesh.empty());
	EXPECT_EQ(mesh.vertexCount(), 0u);
	EXPECT_EQ(mesh.indexCount(), 0u);
	static_assert(std::is_same_v<SimpleMesh::Index, std::uint32_t>);
	EXPECT_THROW((void)mesh.content(), std::logic_error);
}

TEST(MeshTest, BuilderReservesBuildsQuadAndPreservesManualIndexOrder)
{
	SimpleMesh::Builder builder;
	builder.reserve(8, 12);
	const auto first = builder.addVertex({0.0f, 0.0f});
	const auto second = builder.addVertex({1.0f, 0.0f});
	const auto third = builder.addVertex({0.0f, 1.0f});
	builder.addTriangle(third, second, first);
	auto mesh = std::move(builder).build();

	EXPECT_EQ(mesh.vertexCount(), 3u);
	EXPECT_EQ(mesh.indexCount(), 3u);
	EXPECT_FALSE(mesh.empty());
	EXPECT_EQ(mesh.vertexLayout().stride(), sizeof(SimpleVertex));
	EXPECT_EQ(mesh.vertices()[1].x, 1.0f);
	const auto indices = mesh.indices();
	EXPECT_EQ(indices[0], third);
	EXPECT_EQ(indices[1], second);
	EXPECT_EQ(indices[2], first);
}

TEST(MeshTest, EmptyBuiltMeshHasLayoutAndSharedCopiesRetainContent)
{
	SimpleMesh mesh = std::move(SimpleMesh::Builder{}).build();
	EXPECT_TRUE(mesh.empty());
	EXPECT_NO_THROW((void)mesh.content());
	EXPECT_EQ(mesh.vertexLayout().stride(), sizeof(SimpleVertex));

	SimpleMesh copy = mesh;
	EXPECT_EQ(copy.vertexCount(), 0u);
	EXPECT_EQ(&copy.content(), &mesh.content());
}

TEST(MeshTest, MissingVertexIndicesAndConsumedBuilderAreRejected)
{
	SimpleMesh::Builder builder;
	EXPECT_THROW(builder.addIndex(0), std::out_of_range);
	(void)builder.addVertex({0.0f, 0.0f});
	EXPECT_THROW(builder.addIndex(1), std::out_of_range);
	auto mesh = std::move(builder).build();
	EXPECT_THROW((void)builder.addVertex({1.0f, 1.0f}), std::logic_error);
	EXPECT_THROW(builder.reserve(1, 1), std::logic_error);
}

TEST(ColorMesh2DTest, QuadRetainsPayloadIndicesAndExpectedAttributeLayout)
{
	spk::ColorMesh2D::Builder builder;
	const spk::Color red{1.0f, 0.0f, 0.0f, 0.5f};
	builder.addShape(
		{{0.0f, 0.0f}, -1.0f, red},
		{{0.0f, 2.0f}, -1.0f, red},
		{{3.0f, 2.0f}, -1.0f, red},
		{{3.0f, 0.0f}, -1.0f, red});
	auto mesh = std::move(builder).build();

	EXPECT_EQ(mesh.vertexCount(), 4u);
	EXPECT_EQ(mesh.indexCount(), 6u);
	const auto vertices = mesh.vertices();
	EXPECT_EQ(vertices[2].position, spk::Vector2(3.0f, 2.0f));
	EXPECT_FLOAT_EQ(vertices[2].depth, -1.0f);
	EXPECT_EQ(vertices[2].color, red);
	expectStandardAttribute(mesh, 0, 0, 2, 0);
	expectStandardAttribute(mesh, 1, 1, 1, sizeof(float) * 2);
	expectStandardAttribute(mesh, 2, 2, 4, sizeof(float) * 3);
	EXPECT_EQ(mesh.vertexLayout().stride(), sizeof(spk::ColorVertex2D));
}

TEST(ColorMesh2DTest, OneVertexAndMultipleShapesRetainCountsAcrossCopiesAndMoves)
{
	spk::ColorMesh2D::Builder builder;
	(void)builder.addVertex({{1.0f, 2.0f}, 3.0f, {0.1f, 0.2f, 0.3f, 0.4f}});
	auto oneVertex = std::move(builder).build();
	EXPECT_EQ(oneVertex.vertexCount(), 1u);
	EXPECT_TRUE(oneVertex.empty());
	spk::ColorMesh2D copy = oneVertex;
	spk::ColorMesh2D moved = std::move(copy);
	EXPECT_EQ(moved.vertexCount(), 1u);
}

TEST(TextureMesh2DTest, PayloadAllowsBoundaryAndOutsideUVsWithExpectedLayout)
{
	spk::TextureMesh2D::Builder builder;
	const auto a = builder.addVertex({{0.0f, 0.0f}, 0.25f, {-1.0f, 0.0f}});
	const auto b = builder.addVertex({{2.0f, 0.0f}, 0.5f, {1.0f, 0.0f}});
	const auto c = builder.addVertex({{0.0f, 2.0f}, 0.75f, {0.0f, 2.0f}});
	builder.addTriangle(a, b, c);
	auto mesh = std::move(builder).build();
	const auto vertices = mesh.vertices();
	EXPECT_EQ(vertices[0].uv, spk::Vector2(-1.0f, 0.0f));
	EXPECT_EQ(vertices[2].uv, spk::Vector2(0.0f, 2.0f));
	expectStandardAttribute(mesh, 0, 0, 2, 0);
	expectStandardAttribute(mesh, 1, 1, 1, sizeof(float) * 2);
	expectStandardAttribute(mesh, 2, 2, 2, sizeof(float) * 3);
	EXPECT_EQ(mesh.vertexLayout().stride(), sizeof(spk::Texture2DVertex));
}

TEST(TextureMesh3DTest, PayloadNormalsWindingUVsAndLayoutArePreserved)
{
	spk::TextureMesh3D::Builder builder;
	const auto a = builder.addVertex({{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f}});
	const auto b = builder.addVertex({{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 2.0f}, {1.0f, 0.0f}});
	const auto c = builder.addVertex({{0.0f, 1.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f}});
	builder.addTriangle(a, c, b);
	auto mesh = std::move(builder).build();

	const auto vertices = mesh.vertices();
	EXPECT_EQ(vertices[0].normal, spk::Vector3(0.0f, 0.0f, 0.0f));
	EXPECT_EQ(vertices[1].normal, spk::Vector3(0.0f, 0.0f, 2.0f));
	const auto indices = mesh.indices();
	EXPECT_EQ(indices[0], a);
	EXPECT_EQ(indices[1], c);
	EXPECT_EQ(indices[2], b);
	expectStandardAttribute(mesh, 0, 0, 3, 0);
	expectStandardAttribute(mesh, 1, 1, 3, sizeof(float) * 3);
	expectStandardAttribute(mesh, 2, 2, 2, sizeof(float) * 6);
	EXPECT_EQ(mesh.vertexLayout().stride(), sizeof(spk::Texture3DVertex));
}

TEST(MeshTest, VertexIndexOverflowIsRejectedBeforeMutation)
{
	BoundaryMesh::Builder builder;
	EXPECT_THROW((void)builder.addVertex({1.0f, 2.0f}), std::overflow_error);
}

TEST(MeshTest, BatchedVerticesAndIndicesPreservePayloadAndValidateBounds)
{
	SimpleMesh::Builder builder;
	const std::array<SimpleVertex, 3> vertices{{{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}}};
	const std::array<SimpleVertex, 1> extra{{{2.0f, 2.0f}}};
	EXPECT_EQ(builder.addVertices(vertices), 0u);
	EXPECT_EQ(builder.addVertices(extra), 3u);
	const std::array<std::uint32_t, 6> indices{{0, 1, 2, 2, 1, 3}};
	builder.addIndices(indices);
	const std::array<std::uint32_t, 1> invalid{{4}};
	EXPECT_THROW(builder.addIndices(invalid), std::out_of_range);
	const auto mesh = std::move(builder).build();
	EXPECT_EQ(mesh.vertexCount(), 4u);
	EXPECT_EQ(mesh.indexCount(), indices.size());
	EXPECT_EQ(mesh.vertices()[3].y, 2.0f);
	const auto actual = mesh.indices();
	EXPECT_TRUE(std::equal(actual.begin(), actual.end(), indices.begin()));
}

TEST(MeshTest, BatchVertexIndexOverflowIsRejectedBeforeMutation)
{
	BoundaryMesh::Builder builder;
	const std::array<SimpleVertex, 1> vertices{{{1.0f, 2.0f}}};
	EXPECT_THROW((void)builder.addVertices(vertices), std::overflow_error);
}

TEST(MeshTest, GeneratedVerticesAndSequentialIndicesPreservePayload)
{
	SimpleMesh::Builder builder;
	EXPECT_EQ(builder.addGeneratedVertices(4, [](std::size_t index) {
		return SimpleVertex{static_cast<float>(index), static_cast<float>(index * index)};
	}),
			  0u);
	builder.addSequentialIndices(4);
	const auto mesh = std::move(builder).build();
	EXPECT_EQ(mesh.vertexCount(), 4u);
	EXPECT_EQ(mesh.indexCount(), 4u);
	const auto vertices = mesh.vertices();
	const auto indices = mesh.indices();
	for (std::size_t index = 0; index < 4; ++index)
	{
		EXPECT_FLOAT_EQ(vertices[index].x, static_cast<float>(index));
		EXPECT_FLOAT_EQ(vertices[index].y, static_cast<float>(index * index));
		EXPECT_EQ(indices[index], index);
	}
}

TEST(MeshTest, GeneratedVertexOverflowAndSequentialIndexBoundsAreRejected)
{
	BoundaryMesh::Builder overflow;
	EXPECT_THROW((void)overflow.addGeneratedVertices(1, [](std::size_t) {
		return SimpleVertex{1.0f, 2.0f};
	}),
				 std::overflow_error);

	SimpleMesh::Builder builder;
	EXPECT_THROW(builder.addSequentialIndices(1), std::out_of_range);
	(void)builder.addVertex({1.0f, 2.0f});
	EXPECT_THROW(builder.addSequentialIndices(2), std::out_of_range);
	builder.addSequentialIndices(1);
	EXPECT_EQ(std::move(builder).build().indexCount(), 1u);
}

TEST(MeshTest, PublishedMeshKeepsItsCpuBuffersAtStableAddresses)
{
	SimpleMesh::Builder builder;
	(void)builder.addVertex({1.0f, 2.0f});
	builder.addIndex(0);
	auto mesh = std::move(builder).build();
	auto copy = mesh;
	const auto *vertices = &mesh.vertexBuffer();
	const auto *indices = &mesh.indexBuffer();
	ASSERT_NE(vertices, nullptr);
	ASSERT_NE(indices, nullptr);
	mesh = SimpleMesh{};
	EXPECT_EQ(&copy.vertexBuffer(), vertices);
	EXPECT_EQ(&copy.indexBuffer(), indices);
	EXPECT_FLOAT_EQ(spk::byteView<const SimpleVertex>(vertices->data())[0].y, 2.0f);
	EXPECT_EQ(spk::byteView<const std::uint32_t>(indices->data())[0], 0u);
}

TEST(MeshTest, PublishedMeshAllocationsReturnToTheirCapacityPools)
{
	const std::byte *vertexAddress = nullptr;
	const std::byte *indexAddress = nullptr;
	spk::ByteStream retainedVertices;
	{
		SimpleMesh::Builder builder;
		builder.reserve(512, 16);
		(void)builder.addGeneratedVertices(1024, [](std::size_t index) {
			return SimpleVertex{static_cast<float>(index), 0.0f};
		});
		builder.addSequentialIndices(1024);
		auto mesh = std::move(builder).build();
		vertexAddress = mesh.vertexBuffer().data().data();
		indexAddress = mesh.indexBuffer().data().data();
		retainedVertices = mesh.vertexBuffer();
	}
	spk::ByteStream::Writer indexWriter(1024 * sizeof(std::uint32_t));
	indexWriter.resize(sizeof(std::uint32_t));
	EXPECT_EQ(indexWriter.data().data(), indexAddress);
	spk::ByteStream::Writer otherVertices(1024 * sizeof(SimpleVertex));
	otherVertices.resize(sizeof(SimpleVertex));
	EXPECT_NE(otherVertices.data().data(), vertexAddress);
	retainedVertices = {};
	spk::ByteStream::Writer recycledVertices(1024 * sizeof(SimpleVertex));
	recycledVertices.resize(sizeof(SimpleVertex));
	EXPECT_EQ(recycledVertices.data().data(), vertexAddress);
}

TEST(MeshTest, HeadlessWorkerCanPublishSurfaceAndShadowMeshes)
{
	auto result = std::async(std::launch::async, [] {
		spk::TextureMesh3D::Builder builder;
		const auto a = builder.addVertex({{0, 0, 0}, {0, 0, 1}, {0, 0}});
		const auto b = builder.addVertex({{1, 0, 0}, {0, 0, 1}, {1, 0}});
		const auto c = builder.addVertex({{0, 1, 0}, {0, 0, 1}, {0, 1}});
		builder.addTriangle(a, b, c);
		auto surface = std::move(builder).build();
		auto shadow = spk::ShadowMap::Mesh::from(surface, [](const spk::Texture3DVertex &vertex) {
			return vertex.position;
		});
		return std::pair{std::move(surface), std::move(shadow)};
	});
	auto [surface, shadow] = result.get();
	ASSERT_EQ(surface.vertexCount(), 3u);
	ASSERT_EQ(shadow.vertexCount(), 3u);
	EXPECT_EQ(surface.indexCount(), 3u);
	EXPECT_EQ(shadow.indexCount(), 3u);
	EXPECT_EQ(surface.vertices()[1].position, shadow.vertices()[1]);
	auto publication = surface.vertexBuffer();
	const auto *address = publication.data().data();
	surface = {};
	EXPECT_EQ(publication.data().data(), address);
	EXPECT_EQ(publication.size(), 3 * sizeof(spk::Texture3DVertex));
}
