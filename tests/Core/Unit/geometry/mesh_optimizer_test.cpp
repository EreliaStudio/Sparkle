#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <type_traits>
#include <utility>

#include "geometry/geometric_mesh.hpp"
#include "geometry/detail/mesh_bvh.hpp"
#include "geometry/texture_mesh_3d.hpp"

namespace
{
	using Mesh = spk::Mesh<spk::Vector3>;

	spk::Geometry::Detail::MeshBVH buildIndex(const spk::Geometry::Mesh &mesh)
	{
		spk::Geometry::Detail::MeshBVH::Builder builder;
		builder.setMesh(mesh);
		return std::move(builder).build();
	}

	void square(Mesh::Builder<Mesh> &builder, spk::Vector3 a, spk::Vector3 b, spk::Vector3 c, spk::Vector3 d)
	{
		builder.addShape(a, b, c, d);
	}

	double area(const Mesh &mesh)
	{
		double result = 0;
		const auto vertices = mesh.vertices();
		const auto indices = mesh.indices();
		for (std::size_t i = 0; i < indices.size(); i += 3)
		{
			const auto a = vertices[indices[i]];
			const auto b = vertices[indices[i + 1]] - a;
			const auto c = vertices[indices[i + 2]] - a;
			const double x = static_cast<double>(b.y) * c.z - static_cast<double>(b.z) * c.y;
			const double y = static_cast<double>(b.z) * c.x - static_cast<double>(b.x) * c.z;
			const double z = static_cast<double>(b.x) * c.y - static_cast<double>(b.y) * c.x;
			result += std::sqrt(x * x + y * y + z * z) * 0.5;
		}
		return result;
	}

	bool coversXY(const Mesh &mesh, double x, double y)
	{
		const auto vertices = mesh.vertices();
		const auto indices = mesh.indices();
		const auto side = [x, y](const spk::Vector3 &a, const spk::Vector3 &b) {
			return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
		};
		for (std::size_t i = 0; i < indices.size(); i += 3)
		{
			const auto &a = vertices[indices[i]];
			const auto &b = vertices[indices[i + 1]];
			const auto &c = vertices[indices[i + 2]];
			const auto ab = side(a, b);
			const auto bc = side(b, c);
			const auto ca = side(c, a);
			if ((ab >= 0 && bc >= 0 && ca >= 0) || (ab <= 0 && bc <= 0 && ca <= 0))
			{
				return true;
			}
		}
		return false;
	}
}

TEST(MeshOptimizerTest, TiledCubeReducesToTwelveTriangles)
{
	Mesh::Builder<Mesh> builder;
	for (std::size_t axis = 0; axis < 3; ++axis)
	{
		for (const float plane : {0.0f, 16.0f})
		{
			const auto vertex = [axis, plane](float u, float v) {
				spk::Vector3 value{};
				value.data[axis] = plane;
				value.data[(axis + 1) % 3] = u;
				value.data[(axis + 2) % 3] = v;
				return value;
			};
			for (int x = 0; x < 16; ++x)
			{
				for (int y = 0; y < 16; ++y)
				{
					const float u = static_cast<float>(x);
					const float v = static_cast<float>(y);
					const auto a = vertex(u, v);
					const auto b = vertex(u + 1, v);
					const auto c = vertex(u + 1, v + 1);
					const auto d = vertex(u, v + 1);
					if (plane == 0)
					{
						square(builder, a, d, c, b);
					}
					else
					{
						square(builder, a, b, c, d);
					}
				}
			}
		}
	}
	const auto source = std::move(builder).build();
	const auto optimized = spk::Geometry::Mesh::optimizedFrom(source);
	EXPECT_EQ(source.indexCount() / 3, 3072u);
	EXPECT_EQ(optimized.indexCount() / 3, 12u);
	EXPECT_EQ(optimized.vertexCount(), 8u);
	EXPECT_DOUBLE_EQ(area(source), area(optimized));
	const auto original = buildIndex(spk::Geometry::Mesh::from(source, [](const spk::Vector3 &position) {
		return position;
	}));
	const auto reduced = buildIndex(optimized);
	EXPECT_EQ(original.boundingBox(), reduced.boundingBox());
	EXPECT_EQ(reduced.triangleCount(), 12u);
}

TEST(MeshOptimizerTest, SlopedPlaneKeepsExactSurface)
{
	Mesh::Builder<Mesh> builder;
	for (int x = 0; x < 4; ++x)
	{
		const float u = static_cast<float>(x);
		square(builder, {u, 0, u}, {u + 1, 0, u + 1}, {u + 1, 1, u + 1}, {u, 1, u});
	}
	const auto source = std::move(builder).build();
	const auto optimized = spk::Geometry::Mesh::optimizedFrom(source);
	EXPECT_EQ(optimized.indexCount() / 3, 2u);
	EXPECT_NEAR(area(source), area(optimized), 1.0e-12);
}

TEST(MeshOptimizerTest, PreservesHoleAndConcaveBoundary)
{
	for (const bool hole : {false, true})
	{
		Mesh::Builder<Mesh> builder;
		for (int x = 0; x < 3; ++x)
		{
			for (int y = 0; y < 3; ++y)
			{
				if ((hole && x == 1 && y == 1) || (!hole && x >= 1 && y >= 1))
				{
					continue;
				}
				const float u = static_cast<float>(x);
				const float v = static_cast<float>(y);
				square(builder, {u, v, 0}, {u + 1, v, 0}, {u + 1, v + 1, 0}, {u, v + 1, 0});
			}
		}
		const auto source = std::move(builder).build();
		const auto optimized = spk::Geometry::Mesh::optimizedFrom(source);
		EXPECT_EQ(optimized.indexCount(), source.indexCount());
		EXPECT_DOUBLE_EQ(area(source), area(optimized));
		for (int x = -1; x < 7; ++x)
		{
			for (int y = -1; y < 7; ++y)
			{
				const double u = x * 0.5 + 0.125;
				const double v = y * 0.5 + 0.125;
				EXPECT_EQ(coversXY(source, u, v), coversXY(optimized, u, v));
			}
		}
		EXPECT_FALSE(coversXY(optimized, 1.5, 1.5));
	}
}

TEST(MeshOptimizerTest, RemovesExactDuplicatesAndZeroAreaTriangles)
{
	Mesh::Builder<Mesh> builder;
	const auto a = builder.addVertex({0, 0, 0});
	const auto b = builder.addVertex({1, 0, 0});
	const auto c = builder.addVertex({0, 1, 0});
	const auto duplicate = builder.addVertex({0, 0, 0});
	const auto collinear = builder.addVertex({2, 0, 0});
	builder.addTriangle(a, b, c);
	builder.addTriangle(b, c, duplicate);
	builder.addTriangle(a, duplicate, b);
	builder.addTriangle(a, b, collinear);
	builder.addTriangle(c, b, a);
	const auto optimized = spk::Geometry::Mesh::optimizedFrom(std::move(builder).build());
	EXPECT_EQ(optimized.vertexCount(), 3u);
	EXPECT_EQ(optimized.indexCount() / 3, 2u);
}

TEST(MeshOptimizerTest, PreservesSmallCreaseWithoutSnapping)
{
	Mesh::Builder<Mesh> builder;
	const auto a = builder.addVertex({0, 0, 0});
	const auto b = builder.addVertex({1, 0, 0});
	const auto c = builder.addVertex({1, 1, 0});
	const auto d = builder.addVertex({0, 1, 0.0000001f});
	builder.addTriangle(a, b, c);
	builder.addTriangle(a, c, d);
	const auto source = std::move(builder).build();
	const auto optimized = spk::Geometry::Mesh::optimizedFrom(source);
	EXPECT_EQ(optimized.indexCount(), source.indexCount());
	const auto original = buildIndex(spk::Geometry::Mesh::from(source, [](const spk::Vector3 &position) {
		return position;
	}));
	const auto reduced = buildIndex(optimized);
	EXPECT_EQ(original.boundingBox(), reduced.boundingBox());
}

TEST(MeshOptimizerTest, RejectsInvalidInputAndSupportsEmpty)
{
	EXPECT_TRUE(spk::Geometry::Mesh::optimizedFrom(Mesh{}).empty());
	Mesh::Builder<Mesh> incomplete;
	incomplete.addIndex(incomplete.addVertex({0, 0, 0}));
	EXPECT_THROW((void)spk::Geometry::Mesh::optimizedFrom(std::move(incomplete).build()), std::invalid_argument);
	Mesh::Builder<Mesh> nonfinite;
	const auto a = nonfinite.addVertex({(std::numeric_limits<float>::infinity)(), 0, 0});
	nonfinite.addTriangle(a, a, a);
	EXPECT_THROW((void)spk::Geometry::Mesh::optimizedFrom(std::move(nonfinite).build()), std::invalid_argument);
}

TEST(MeshOptimizerTest, ExtractsPositionsFromTexturedMesh)
{
	spk::TextureMesh3D::Builder builder;
	for (int x = 0; x < 4; ++x)
	{
		const float u = static_cast<float>(x);
		builder.addShape(
			{{u, 0, 0}, {0, 0, 1}, {0, 0}},
			{{u + 1, 0, 0}, {0, 0, 1}, {1, 0}},
			{{u + 1, 1, 0}, {0, 0, 1}, {1, 1}},
			{{u, 1, 0}, {0, 0, 1}, {0, 1}});
	}
	const auto source = std::move(builder).build();
	std::size_t calls = 0;
	const auto optimized = spk::Geometry::Mesh::optimizedFrom(source, [&](const spk::Texture3DVertex &vertex) {
		++calls;
		return vertex.position;
	});
	static_assert(std::is_same_v<std::remove_cvref_t<decltype(optimized)>, spk::Geometry::Mesh>);
	EXPECT_EQ(calls, source.vertexCount());
	EXPECT_EQ(optimized.indexCount(), 6u);
	EXPECT_EQ(optimized.vertexCount(), 4u);
	EXPECT_EQ(source.indexCount(), 24u);
	EXPECT_DOUBLE_EQ(area(optimized), 4.0);
	const auto bvh = buildIndex(optimized);
	EXPECT_EQ(bvh.mesh().identifier(), optimized.identifier());
}
