#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>

#include "engine/rendering/voxel/graphics.hpp"
#include "core/geometry/color_mesh_2d.hpp"
#include "core/geometry/texture_mesh_2d.hpp"
#include "core/geometry/texture_mesh_3d.hpp"
#include "gpu/opengl/vertex_layouts.hpp"
#include "gpu/opengl/mesh_buffer.hpp"
#include "engine/voxel/geometry.hpp"
#include "sparkle_test/open_gl_test_context.hpp"

namespace
{
	spk::TextureMesh3D makeMesh(float extent = 1.0f)
	{
		spk::TextureMesh3D::Builder builder;
		const auto a = builder.addVertex({{0, 0, 0}, {0, 0, 1}, {0, 0}});
		const auto b = builder.addVertex({{extent, 0, 0}, {0, 0, 1}, {1, 0}});
		const auto c = builder.addVertex({{0, extent, 0}, {0, 0, 1}, {0, 1}});
		builder.addTriangle(a, b, c);
		return std::move(builder).build();
	}
}

TEST(MeshBufferBindingTest, BindsEachPublicationWithoutCopying)
{
	auto mesh = makeMesh();
	spk::MeshBuffer layout(spk::MeshVertexLayout::texture3D());
	layout.vertexBuffer().bind(mesh.vertexBuffer());
	EXPECT_EQ(layout.vertexBuffer().buffer()->data().data(), mesh.vertexBuffer().data().data());
	EXPECT_EQ(layout.indexBuffer().buffer(), nullptr);
	layout.indexBuffer().bind(mesh.indexBuffer());
	EXPECT_EQ(layout.indexBuffer().buffer()->data().data(), mesh.indexBuffer().data().data());
	EXPECT_EQ(layout.vertexBuffer().stride(), sizeof(spk::Texture3DVertex));
	EXPECT_EQ(layout.vertexBuffer().attributes().size(), 3u);
	EXPECT_EQ(layout.indexBuffer().count(), 3u);
}

TEST(MeshBufferBindingTest, IndependentBuffersCanUploadAfterSourceMeshDestruction)
{
	auto &openGL = sparkle_test::OpenGLTestContext::instance();
	openGL.reset();
	auto mesh = makeMesh();
	const auto *vertexAddress = mesh.vertexBuffer().data().data();
	const auto *indexAddress = mesh.indexBuffer().data().data();
	spk::MeshBuffer layout;
	layout.vertexBuffer().setLayout(spk::MeshVertexLayout::texture3D());
	layout.indexBuffer().setType(spk::IndexBuffer::Type::UnsignedInt);
	layout.vertexBuffer().bind(mesh.vertexBuffer());
	layout.indexBuffer().bind(mesh.indexBuffer());
	mesh = {};

	ASSERT_EQ(layout.vertexBuffer().buffer()->data().data(), vertexAddress);
	ASSERT_EQ(layout.indexBuffer().buffer()->data().data(), indexAddress);
	EXPECT_NO_THROW(layout.activate(openGL.renderContext()));
	const auto vertices = layout.vertexBuffer().retrieve(openGL.renderContext());
	const auto indices = layout.indexBuffer().retrieve(openGL.renderContext());
	ASSERT_EQ(vertices.size(), 3 * sizeof(spk::Texture3DVertex));
	ASSERT_EQ(indices.size(), 3 * sizeof(std::uint32_t));
	EXPECT_EQ(std::memcmp(vertices.data(), vertexAddress, vertices.size()), 0);
	EXPECT_EQ(std::memcmp(indices.data(), indexAddress, indices.size()), 0);
}

TEST(MeshBufferBindingTest, RebindingVerticesDoesNotReplaceIndices)
{
	auto &openGL = sparkle_test::OpenGLTestContext::instance();
	openGL.reset();
	const auto first = makeMesh();
	const auto second = makeMesh(2.0f);
	spk::MeshBuffer layout;
	layout.vertexBuffer().setLayout(spk::MeshVertexLayout::texture3D());
	layout.indexBuffer().setType(spk::IndexBuffer::Type::UnsignedInt);
	layout.vertexBuffer().bind(first.vertexBuffer());
	layout.indexBuffer().bind(first.indexBuffer());
	layout.activate(openGL.renderContext());

	const auto indexGeneration = layout.indexBuffer().generation();
	const auto indexAddress = layout.indexBuffer().buffer()->data().data();
	const auto vertexIdentifier = layout.vertexBuffer().identifier();
	layout.vertexBuffer().bind(second.vertexBuffer());
	layout.activate(openGL.renderContext());
	EXPECT_EQ(layout.vertexBuffer().identifier(), vertexIdentifier);
	EXPECT_EQ(layout.indexBuffer().generation(), indexGeneration);
	EXPECT_EQ(layout.indexBuffer().buffer()->data().data(), indexAddress);
	const auto retrieved = layout.vertexBuffer().retrieve(openGL.renderContext());
	ASSERT_EQ(retrieved.size(), second.vertexBuffer().size());
	EXPECT_EQ(std::memcmp(retrieved.data(), second.vertexBuffer().data().data(), retrieved.size()), 0);
	EXPECT_EQ(first.vertices()[1].position.x, 1.0f);
	EXPECT_EQ(second.vertices()[1].position.x, 2.0f);
}

TEST(MeshBufferBindingTest, UnbindingOneBufferRecyclesOnlyItsOwnPublication)
{
	auto mesh = makeMesh();
	const auto vertexSize = mesh.vertexBuffer().size();
	const auto indexSize = mesh.indexBuffer().size();
	const auto *vertexAddress = mesh.vertexBuffer().data().data();
	const auto *indexAddress = mesh.indexBuffer().data().data();
	spk::MeshBuffer layout;
	layout.vertexBuffer().setLayout(spk::MeshVertexLayout::texture3D());
	layout.indexBuffer().setType(spk::IndexBuffer::Type::UnsignedInt);
	layout.vertexBuffer().bind(mesh.vertexBuffer());
	layout.indexBuffer().bind(mesh.indexBuffer());
	mesh = {};

	spk::ByteStream::Writer otherVertices(vertexSize);
	otherVertices.resize(1);
	EXPECT_NE(otherVertices.data().data(), vertexAddress);
	spk::ByteStream::Writer otherIndices(indexSize);
	otherIndices.resize(1);
	EXPECT_NE(otherIndices.data().data(), indexAddress);

	layout.vertexBuffer().unbind();
	spk::ByteStream::Writer recycledVertices(vertexSize);
	recycledVertices.resize(1);
	EXPECT_EQ(recycledVertices.data().data(), vertexAddress);
	EXPECT_EQ(layout.indexBuffer().buffer()->data().data(), indexAddress);

	layout.indexBuffer().unbind();
	spk::ByteStream::Writer recycledIndices(indexSize);
	recycledIndices.resize(1);
	EXPECT_EQ(recycledIndices.data().data(), indexAddress);
}

TEST(MeshBufferBindingTest, ShallowLayoutCopyKeepsResourceIdentityAndPublications)
{
	auto &openGL = sparkle_test::OpenGLTestContext::instance();
	openGL.reset();
	const auto mesh = makeMesh();
	spk::MeshBuffer copy;
	{
		spk::MeshBuffer original;
		original.vertexBuffer().setLayout(spk::MeshVertexLayout::texture3D());
		original.indexBuffer().setType(spk::IndexBuffer::Type::UnsignedInt);
		original.vertexBuffer().bind(mesh.vertexBuffer());
		original.indexBuffer().bind(mesh.indexBuffer());
		copy = original;
		EXPECT_EQ(copy.vertexBuffer().identifier(), original.vertexBuffer().identifier());
		EXPECT_EQ(copy.indexBuffer().identifier(), original.indexBuffer().identifier());
		const spk::MeshBuffer constructed(original);
		EXPECT_EQ(constructed.vertexBuffer().identifier(), original.vertexBuffer().identifier());
		EXPECT_EQ(constructed.indexBuffer().identifier(), original.indexBuffer().identifier());
	}
	EXPECT_EQ(copy.vertexBuffer().buffer()->data().data(), mesh.vertexBuffer().data().data());
	EXPECT_NO_THROW(copy.activate(openGL.renderContext()));
	const auto vertices = copy.vertexBuffer().retrieve(openGL.renderContext());
	ASSERT_EQ(vertices.size(), mesh.vertexBuffer().size());
	EXPECT_EQ(std::memcmp(vertices.data(), mesh.vertexBuffer().data().data(), vertices.size()), 0);
}

TEST(MeshBufferBindingTest, ShallowCopiesObserveExplicitRebinding)
{
	const auto first = makeMesh();
	const auto second = makeMesh(2.0f);
	spk::MeshBuffer layout;
	layout.vertexBuffer().setLayout(spk::MeshVertexLayout::texture3D());
	layout.indexBuffer().setType(spk::IndexBuffer::Type::UnsignedInt);
	layout.vertexBuffer().bind(first.vertexBuffer());
	layout.indexBuffer().bind(first.indexBuffer());
	const auto copy = layout;
	layout.vertexBuffer().bind(second.vertexBuffer());
	EXPECT_EQ(copy.vertexBuffer().buffer()->data().data(), second.vertexBuffer().data().data());
	EXPECT_EQ(copy.indexBuffer().buffer()->data().data(), first.indexBuffer().data().data());
}

TEST(MeshBufferBindingTest, BuiltinLayoutsDescribeNativeVertexFields)
{
	const auto &color = spk::MeshVertexLayout::color2D();
	ASSERT_EQ(color.attributes().size(), 3u);
	EXPECT_EQ(color.stride(), sizeof(spk::ColorVertex2D));
	EXPECT_EQ(color.attributes()[0].offset, offsetof(spk::ColorVertex2D, position));
	EXPECT_EQ(color.attributes()[1].offset, offsetof(spk::ColorVertex2D, depth));
	EXPECT_EQ(color.attributes()[2].offset, offsetof(spk::ColorVertex2D, color));

	const auto &texture2D = spk::MeshVertexLayout::texture2D();
	ASSERT_EQ(texture2D.attributes().size(), 3u);
	EXPECT_EQ(texture2D.stride(), sizeof(spk::Texture2DVertex));
	EXPECT_EQ(texture2D.attributes()[2].offset, offsetof(spk::Texture2DVertex, uv));

	const auto &texture3D = spk::MeshVertexLayout::texture3D();
	ASSERT_EQ(texture3D.attributes().size(), 3u);
	EXPECT_EQ(texture3D.stride(), sizeof(spk::Texture3DVertex));
	EXPECT_EQ(texture3D.attributes()[1].offset, offsetof(spk::Texture3DVertex, normal));
	EXPECT_EQ(texture3D.attributes()[2].offset, offsetof(spk::Texture3DVertex, uv));

	const auto &shadow = spk::MeshVertexLayout::shadow();
	ASSERT_EQ(shadow.attributes().size(), 1u);
	EXPECT_EQ(shadow.stride(), sizeof(spk::Vector3));

	const auto &voxel = spk::MeshVertexLayout::voxel();
	ASSERT_EQ(voxel.attributes().size(), 4u);
	EXPECT_EQ(voxel.stride(), sizeof(spk::Voxel::Geometry::Vertex));
	EXPECT_EQ(voxel.attributes()[3].offset, offsetof(spk::Voxel::Geometry::Vertex, materialIndex));
	EXPECT_EQ(voxel.attributes()[3].attribute.type, spk::VertexLayout::Attribute::Type::UnsignedInt);
	EXPECT_EQ(voxel.attributes()[3].attribute.interpretation, spk::VertexLayout::Interpretation::Integer);
}

TEST(MeshBufferBindingTest, SameCpuMeshCanHaveDifferentGraphicsLayouts)
{
	const auto mesh = makeMesh();
	spk::VertexLayout positionOnly;
	positionOnly.addAttribute(5, spk::VertexLayout::Attribute::Type::Float, 3);
	positionOnly.addPadding(sizeof(spk::Texture3DVertex) - sizeof(spk::Vector3));
	spk::MeshBuffer first(spk::MeshVertexLayout::texture3D());
	spk::MeshBuffer second(positionOnly);
	first.vertexBuffer().bind(mesh.vertexBuffer());
	second.vertexBuffer().bind(mesh.vertexBuffer());
	first.indexBuffer().bind(mesh.indexBuffer());
	second.indexBuffer().bind(mesh.indexBuffer());

	EXPECT_EQ(first.vertexBuffer().buffer()->data().data(), second.vertexBuffer().buffer()->data().data());
	ASSERT_EQ(second.vertexBuffer().attributes().size(), 1u);
	EXPECT_EQ(second.vertexBuffer().attributes()[0].attribute.location, 5u);
	EXPECT_EQ(first.vertexBuffer().attributes().size(), 3u);
	EXPECT_EQ(second.vertexBuffer().count(), mesh.vertexCount());
	EXPECT_EQ(second.indexBuffer().count(), mesh.indexCount());
}
