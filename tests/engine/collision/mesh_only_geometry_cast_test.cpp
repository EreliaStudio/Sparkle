#include <gtest/gtest.h>

#include <cmath>

#include "core/geometry/primitive_mesh.hpp"
#include "engine/collision/shape_cast.hpp"

TEST(MeshOnlyGeometryCastTest, DirectMeshQueriesUseSurfaceGeometry)
{
	const auto outer = spk::Geometry::Primitives::cube({}, 4);
	const auto inner = spk::Geometry::Primitives::cube({}, 1);
	const auto identity = spk::Matrix4x4::identity();
	EXPECT_EQ(spk::ShapeCasting::cast(inner, identity, outer, identity, {}).status, spk::ShapeCasting::Status::Miss);
	const auto hit = spk::ShapeCasting::cast(inner, identity, outer, identity, {3, 0, 0});
	ASSERT_TRUE(hit.hit());
	EXPECT_NEAR(hit.time, 0.5, 1e-8);
	EXPECT_FALSE(hit.penetrationDepth);
	EXPECT_EQ(spk::ShapeCasting::cast(spk::Geometry::Mesh{}, identity, outer, identity, {3, 0, 0}).status, spk::ShapeCasting::Status::Miss);
}

TEST(MeshOnlyGeometryCastTest, ZeroRotationMatchesDirectLinearCast)
{
	const auto mesh = spk::Geometry::Primitives::cube({}, 1);
	const auto origin = spk::Matrix4x4::identity();
	const auto target = spk::Matrix4x4::translation(4, 0, 0);
	const spk::ShapeCasting::Motion motion{.translation = {6, 0, 0}};
	const auto linear = spk::ShapeCasting::cast(mesh, origin, mesh, target, motion.translation);
	const auto combined = spk::ShapeCasting::castMotion(mesh, origin, mesh, target, motion);
	ASSERT_TRUE(linear.hit());
	ASSERT_TRUE(combined.hit());
	EXPECT_NEAR(linear.time, 0.5, 1e-8);
	EXPECT_DOUBLE_EQ(linear.time, combined.time);
}
