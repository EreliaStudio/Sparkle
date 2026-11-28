#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>
#include <memory>

#include "geometry/texture_mesh_3d.hpp"
#include "graphics/opengl/mesh_layout.hpp"
#include "sparkle_test/open_gl_test_context.hpp"

namespace
{
	spk::TextureMesh3D makeMesh()
	{
		spk::TextureMesh3D::Builder builder;
		const auto a = builder.addVertex({{0, 0, 0}, {0, 0, 1}, {0, 0}});
		const auto b = builder.addVertex({{1, 0, 0}, {0, 0, 1}, {1, 0}});
		const auto c = builder.addVertex({{0, 1, 0}, {0, 0, 1}, {0, 1}});
		builder.addTriangle(a, b, c);
		return std::move(builder).build();
	}
}

TEST(MeshLayoutTest, ConfiguresAndBindsPublishedBuffersWithoutCopying)
{
	auto mesh = makeMesh();
	const auto layout = spk::MeshLayout::obtain(mesh);
	EXPECT_EQ(layout->vertexBuffer().buffer()->data().data(), mesh.vertexBuffer().data().data());
	EXPECT_EQ(layout->indexBuffer().buffer()->data().data(), mesh.indexBuffer().data().data());
	EXPECT_EQ(layout->vertexBuffer().stride(), sizeof(spk::Texture3DVertex));
	EXPECT_EQ(layout->vertexBuffer().attributes().size(), 3u);
	EXPECT_EQ(layout->indexBuffer().type(), spk::IndexBuffer::Type::UnsignedInt);
	EXPECT_EQ(layout->indexBuffer().count(), 3u);
}

TEST(MeshLayoutTest, SharedMeshCopiesReuseLayoutAndRetainBuffers)
{
	auto mesh = makeMesh();
	auto copy = mesh;
	const auto layout = spk::MeshLayout::obtain(mesh);
	const auto identifier = layout->vertexBuffer().identifier();
	mesh = {};
	EXPECT_EQ(spk::MeshLayout::obtain(copy), layout);
	EXPECT_EQ(layout->vertexBuffer().identifier(), identifier);
	EXPECT_EQ(layout->vertexBuffer().buffer()->data().data(), copy.vertexBuffer().data().data());
}

TEST(MeshLayoutTest, DistinctMeshesUseDistinctResources)
{
	const auto first = makeMesh();
	const auto second = makeMesh();
	EXPECT_NE(spk::MeshLayout::obtain(first)->vertexBuffer().identifier(), spk::MeshLayout::obtain(second)->vertexBuffer().identifier());
	EXPECT_THROW((void)spk::MeshLayout::obtain(spk::TextureMesh3D{}), std::logic_error);
}

TEST(MeshLayoutTest, CacheReleasesLayoutWhenLastMeshOwnerDisappears)
{
	auto mesh = makeMesh();
	auto copy = mesh;
	std::weak_ptr<const spk::LayoutBuffer> cached = spk::MeshLayout::obtain(mesh);
	mesh = {};
	EXPECT_FALSE(cached.expired());
	copy = {};
	EXPECT_TRUE(cached.expired());
}

TEST(MeshLayoutTest, OwningLayoutCanUploadAfterSourceMeshDestruction)
{
	auto &openGL = sparkle_test::OpenGLTestContext::instance();
	openGL.reset();
	auto mesh = makeMesh();
	const auto *vertexAddress = mesh.vertexBuffer().data().data();
	const auto *indexAddress = mesh.indexBuffer().data().data();
	auto layout = spk::MeshLayout::obtain(mesh);
	std::weak_ptr<const spk::LayoutBuffer> lifetime = layout;
	mesh = {};

	ASSERT_EQ(layout->vertexBuffer().buffer()->data().data(), vertexAddress);
	ASSERT_EQ(layout->indexBuffer().buffer()->data().data(), indexAddress);
	EXPECT_NO_THROW(layout->activate(openGL.renderContext()));
	const auto vertices = layout->vertexBuffer().retrieve(openGL.renderContext());
	const auto indices = layout->indexBuffer().retrieve(openGL.renderContext());
	ASSERT_EQ(vertices.size(), 3 * sizeof(spk::Texture3DVertex));
	ASSERT_EQ(indices.size(), 3 * sizeof(std::uint32_t));
	EXPECT_EQ(std::memcmp(vertices.data(), vertexAddress, vertices.size()), 0);
	EXPECT_EQ(std::memcmp(indices.data(), indexAddress, indices.size()), 0);
	layout.reset();
	EXPECT_TRUE(lifetime.expired());
}

TEST(MeshLayoutTest, CpuAllocationsRecycleOnlyAfterGraphicsOwnerReleasesThem)
{
	auto mesh = makeMesh();
	const auto vertexCapacity = mesh.vertexBuffer().size();
	const auto indexCapacity = mesh.indexBuffer().size();
	const auto *vertexAddress = mesh.vertexBuffer().data().data();
	const auto *indexAddress = mesh.indexBuffer().data().data();
	auto layout = spk::MeshLayout::obtain(mesh);
	mesh = {};

	spk::ByteStream::Writer otherVertices(vertexCapacity);
	otherVertices.resize(1);
	EXPECT_NE(otherVertices.data().data(), vertexAddress);
	spk::ByteStream::Writer otherIndices(indexCapacity);
	otherIndices.resize(1);
	EXPECT_NE(otherIndices.data().data(), indexAddress);
	layout.reset();

	spk::ByteStream::Writer recycledVertices(vertexCapacity);
	recycledVertices.resize(1);
	EXPECT_EQ(recycledVertices.data().data(), vertexAddress);
	spk::ByteStream::Writer recycledIndices(indexCapacity);
	recycledIndices.resize(1);
	EXPECT_EQ(recycledIndices.data().data(), indexAddress);
}
