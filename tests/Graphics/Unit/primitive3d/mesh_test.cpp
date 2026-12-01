#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "primitive3d/mesh.hpp"

namespace
{
	using spk::TextureMesh3D;
	using spk::Vector3;

	void expectMesh(const TextureMesh3D &mesh, const Vector3 &minimum, const Vector3 &maximum)
	{
		const auto vertices = mesh.vertices();
		const auto indices = mesh.indices();
		ASSERT_FALSE(vertices.empty());
		ASSERT_FALSE(indices.empty());
		ASSERT_EQ(indices.size() % 3, 0u);
		Vector3 low = vertices.front().position;
		Vector3 high = low;
		for (const auto &vertex : vertices)
		{
			const auto &p = vertex.position;
			low = {(std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z)};
			high = {(std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z)};
			EXPECT_NEAR(vertex.normal.length(), 1.0, 0.0001);
		}
		EXPECT_NEAR(low.x, minimum.x, 0.0001f);
		EXPECT_NEAR(low.y, minimum.y, 0.0001f);
		EXPECT_NEAR(low.z, minimum.z, 0.0001f);
		EXPECT_NEAR(high.x, maximum.x, 0.0001f);
		EXPECT_NEAR(high.y, maximum.y, 0.0001f);
		EXPECT_NEAR(high.z, maximum.z, 0.0001f);
		for (std::size_t i = 0; i < indices.size(); i += 3)
		{
			ASSERT_LT(indices[i], vertices.size());
			ASSERT_LT(indices[i + 1], vertices.size());
			ASSERT_LT(indices[i + 2], vertices.size());
			const auto &a = vertices[indices[i]];
			const auto &b = vertices[indices[i + 1]];
			const auto &c = vertices[indices[i + 2]];
			const auto normal = (b.position - a.position).cross(c.position - a.position);
			EXPECT_GT(normal.length(), 0.0);
			EXPECT_GT(normal.dot(a.normal + b.normal + c.normal), 0.0f);
		}
	}
}

TEST(Primitive3DMeshTest, BoxesUseFullDimensionsAndOutwardFaces)
{
	expectMesh(spk::Primitive3D::boxMesh({1, 2, 3}, {2, 4, 6}), {0, 0, 0}, {2, 4, 6});
	expectMesh(spk::Primitive3D::cubeMesh({}, 2), {-1, -1, -1}, {1, 1, 1});
}

TEST(Primitive3DMeshTest, SphereAndCapsuleHaveCorrectExtentsAndNormals)
{
	expectMesh(spk::Primitive3D::sphereMesh({1, 2, 3}, 2), {-1, 0, 1}, {3, 4, 5});
	expectMesh(spk::Primitive3D::capsuleMesh({}, 0.5f, 1.5f), {-0.5f, -2, -0.5f}, {0.5f, 2, 0.5f});
	expectMesh(spk::Primitive3D::capsuleMesh({}, 1, 0), {-1, -1, -1}, {1, 1, 1});
}

TEST(Primitive3DMeshTest, CylinderConeAndPyramidHaveClosedOutwardSurfaces)
{
	expectMesh(spk::Primitive3D::cylinderMesh({}, 1, 4), {-1, -2, -1}, {1, 2, 1});
	expectMesh(spk::Primitive3D::coneMesh({}, 1, 4), {-1, -2, -1}, {1, 2, 1});
	expectMesh(spk::Primitive3D::pyramidMesh({}, {2, 4, 6}), {-1, -2, -3}, {1, 2, 3});
}

TEST(Primitive3DMeshTest, RejectsInvalidGeometry)
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	EXPECT_THROW((void)spk::Primitive3D::boxMesh({}, {1, 0, 1}), std::invalid_argument);
	EXPECT_THROW((void)spk::Primitive3D::cubeMesh({}, -1), std::invalid_argument);
	EXPECT_THROW((void)spk::Primitive3D::sphereMesh({nan, 0, 0}, 1), std::invalid_argument);
	EXPECT_THROW((void)spk::Primitive3D::sphereMesh({}, nan), std::invalid_argument);
	EXPECT_THROW((void)spk::Primitive3D::capsuleMesh({}, 1, -1), std::invalid_argument);
	EXPECT_THROW((void)spk::Primitive3D::cylinderMesh({}, 1, 0), std::invalid_argument);
	EXPECT_THROW((void)spk::Primitive3D::coneMesh({}, -1, 1), std::invalid_argument);
	EXPECT_THROW((void)spk::Primitive3D::pyramidMesh({}, {1, 1, -1}), std::invalid_argument);
}
