#include <gtest/gtest.h>

#include "core/geometry/primitive_mesh.hpp"
#include "engine/collision/mesh_intersection.hpp"

namespace
{
	spk::Geometry::Mesh triangle(bool reversed = false)
	{
		spk::Geometry::Mesh::Builder builder;
		const auto a = builder.addVertex({0, 0, 0});
		const auto b = builder.addVertex({2, 0, 0});
		const auto c = builder.addVertex({0, 2, 0});
		builder.addTriangle(a, reversed ? c : b, reversed ? b : c);
		return std::move(builder).build();
	}
}

TEST(MeshIntersectionTest, CoplanarityTangencyAndWinding)
{
	const auto a = triangle();
	const auto identity = spk::Matrix4x4::identity();
	for (const auto &b : {triangle(), triangle(true)})
	{
		EXPECT_TRUE(spk::Geometry::intersects(a, identity, b, identity));
		EXPECT_TRUE(spk::Geometry::intersects(a, identity, b, spk::Matrix4x4::translation(2, 0, 0)));
		EXPECT_FALSE(spk::Geometry::intersects(a, identity, b, spk::Matrix4x4::translation(1.5f, 1.5f, 0)));
		EXPECT_FALSE(spk::Geometry::intersects(a, identity, b, spk::Matrix4x4::translation(0, 0, 0.001f)));
	}
}

TEST(MeshIntersectionTest, ContainmentDoesNotImplySurfaceIntersection)
{
	const auto outer = spk::Geometry::Primitives::cube({}, 4);
	const auto inner = spk::Geometry::Primitives::cube({}, 1);
	const auto identity = spk::Matrix4x4::identity();
	EXPECT_FALSE(spk::Geometry::intersects(outer, identity, inner, identity));
	EXPECT_FALSE(spk::Geometry::intersects(inner, identity, outer, identity));
	EXPECT_TRUE(spk::Geometry::intersects(outer, identity, inner, spk::Matrix4x4::translation(1.5f, 0, 0)));
	EXPECT_TRUE(spk::Geometry::intersects(outer, identity, inner, spk::Matrix4x4::translation(2, 0, 0)));
	EXPECT_FALSE(spk::Geometry::intersects(outer, identity, {}, identity));
}
