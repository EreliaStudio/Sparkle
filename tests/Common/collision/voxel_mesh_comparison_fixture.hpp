#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

#include "capsule_terrain_fixture.hpp"
#include "voxel/mesher.hpp"

namespace sparkle_test::voxel_mesh_comparison
{
	using namespace spk;
	template <typename Predicate>
	Geometry::Mesh voxelSurface(const Vector3UInt &size, Predicate occupied)
	{
		const auto registry = sparkle_test::capsule_terrain::definitions();
		Voxel::Volume::Builder volume(size);
		volume.bind(registry);
		for (std::uint32_t x = 0; x < size.x; ++x)
		{
			for (std::uint32_t y = 0; y < size.y; ++y)
			{
				for (std::uint32_t z = 0; z < size.z; ++z)
				{
					if (occupied(x, y, z))
					{
						volume.set({x, y, z}, 1);
					}
				}
			}
		}
		return Voxel::Mesher{}.bake(volume.build(), registry).depthMesh();
	}

	inline Geometry::Mesh tunnel(bool blocked)
	{
		// Floor, two side walls and a roof, all baked by the production mesher.
		// The traversable void is x=2..6, y=1..3, z=3..5.
		return voxelSurface({8, 4, 8}, [blocked](auto x, auto y, auto z) {
			const bool walls = x >= 2 && x < 6 && (z == 2 || z == 5) && (y == 1 || y == 2);
			const bool roof = x >= 2 && x < 6 && z >= 2 && z <= 5 && y == 3;
			const bool backWall = blocked && x == 6 && z >= 3 && z <= 4 && (y == 1 || y == 2);
			return y == 0 || walls || roof || backWall;
		});
	}

	inline Geometry::Mesh fork()
	{
		// Connected U-shaped mesh: a post can enter the empty space between
		// the prongs without touching any surface.
		return voxelSurface({3, 1, 5}, [](auto x, auto, auto z) {
			return x == 0 || z == 0 || z == 4;
		});
	}

	inline Geometry::Mesh posts()
	{
		// Two disjoint surfaces, neither replaced by a convex envelope.
		return voxelSurface({1, 1, 7}, [](auto, auto, auto z) {
			return z == 2 || z == 6;
		});
	}

	inline Geometry::Mesh repeatMesh(const Geometry::Mesh &mesh, int count)
	{
		Geometry::Mesh::Builder builder;
		builder.reserve(mesh.vertexCount() * count, mesh.indexCount() * count);
		const auto vertices = mesh.vertices();
		const auto indices = mesh.indices();
		for (int i = 0; i < count; ++i)
		{
			const auto offset = builder.addGeneratedVertices(vertices.size(), [&](std::size_t j) {
				return vertices[j] + Vector3{0, 0, 10.f * i};
			});
			for (std::size_t j = 0; j < indices.size(); j += 3)
			{
				builder.addTriangle(offset + indices[j], offset + indices[j + 1], offset + indices[j + 2]);
			}
		}
		return std::move(builder).build();
	}

	inline Geometry::Mesh probe(bool octahedron)
	{
		Geometry::Mesh::Builder builder;
		constexpr float h = 0.25f;
		if (octahedron)
		{
			const std::array<Vector3, 6> vertices{Vector3{h, 0, 0}, {-h, 0, 0}, {0, h, 0}, {0, -h, 0}, {0, 0, h}, {0, 0, -h}};
			const auto first = builder.addVertices(vertices);
			for (const auto &face : std::array<std::array<unsigned, 3>, 8>{{{0, 2, 4}, {0, 4, 3}, {0, 3, 5}, {0, 5, 2}, {1, 4, 2}, {1, 3, 4}, {1, 5, 3}, {1, 2, 5}}})
			{
				builder.addTriangle(first + face[0], first + face[1], first + face[2]);
			}
		}
		else
		{
			const std::array<Vector3, 8> vertices{Vector3{-h, -h, -h}, {h, -h, -h}, {h, h, -h}, {-h, h, -h}, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h}};
			const auto first = builder.addVertices(vertices);
			for (const auto &face : std::array<std::array<unsigned, 3>, 12>{{{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4}, {3, 7, 6}, {3, 6, 2}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}}})
			{
				builder.addTriangle(first + face[0], first + face[1], first + face[2]);
			}
		}
		return std::move(builder).build();
	}

	struct Scenario
	{
		const char *name;
		bool blocked;
		Vector3 start;
		Vector3 motion;
		std::optional<double> expected;
	};

	inline const std::array<Scenario, 5> scenarios{{
		{"tunnel_clear", false, {0.5f, 2, 4}, {7, 0, 0}, std::nullopt},
		{"tunnel_frame", false, {0.5f, 2, 2.5f}, {7, 0, 0}, 1.25 / 7},
		{"tunnel_backwall", true, {0.5f, 2, 4}, {7, 0, 0}, 0.75},
		{"tunnel_ceiling", false, {3.5f, 2, 4}, {0, 1.5f, 0}, 0.5},
		{"tunnel_reverse", false, {7.5f, 2, 2.5f}, {-7, 0, 0}, 1.25 / 7}}};

}
