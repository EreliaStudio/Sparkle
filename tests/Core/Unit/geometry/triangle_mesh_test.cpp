#include <gtest/gtest.h>

#include <memory>
#include <type_traits>
#include <utility>

#include "geometry/shadow_mesh.hpp"
#include "geometry/triangle_mesh.hpp"

static_assert(std::is_same_v<spk::TriangleMesh, spk::ShadowMap::Mesh>);

TEST(TriangleMeshTest, ShadowAndPhysicalConsumersShareBuffersAndBounds)
{
	spk::TriangleMesh::Builder builder;
	const auto a = builder.addVertex({-2.0f, 0.0f, 1.0f});
	const auto b = builder.addVertex({3.0f, 4.0f, 1.0f});
	const auto c = builder.addVertex({0.0f, 1.0f, -5.0f});
	builder.addTriangle(a, b, c);

	const auto mesh = std::move(builder).build();
	const spk::ShadowMap::Mesh shadow = mesh;
	const spk::TriangleMesh physical = shadow;
	EXPECT_EQ(physical.identifier(), mesh.identifier());
	EXPECT_EQ(physical.vertices().data(), mesh.vertices().data());
	EXPECT_EQ(physical.indices().data(), mesh.indices().data());
	EXPECT_EQ(std::addressof(physical.bounds()), std::addressof(shadow.bounds()));
	EXPECT_EQ(physical.bounds().minimum, (spk::Vector3{-2.0f, 0.0f, -5.0f}));
	EXPECT_EQ(physical.bounds().maximum, (spk::Vector3{3.0f, 4.0f, 1.0f}));
}

TEST(TriangleMeshTest, ReplacingOneValueDoesNotInvalidateRetainedMesh)
{
	spk::TriangleMesh::Builder builder;
	(void)builder.addVertex({1.0f, 2.0f, 3.0f});
	builder.addTriangle(0, 0, 0);
	auto mesh = std::move(builder).build();
	const auto retained = mesh;
	mesh = spk::TriangleMesh{};
	EXPECT_TRUE(mesh.empty());
	EXPECT_EQ(retained.vertexCount(), 1u);
	EXPECT_EQ(retained.indexCount(), 3u);
	EXPECT_EQ(retained.bounds().minimum, (spk::Vector3{1.0f, 2.0f, 3.0f}));
}
