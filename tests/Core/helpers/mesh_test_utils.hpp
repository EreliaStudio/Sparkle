#pragma once

#include <utility>

#include "core/geometry/geometric_mesh.hpp"
#include "core/geometry/texture_mesh_3d.hpp"

namespace sparkle_test
{
	[[nodiscard]] inline spk::TextureMesh3D makeSourceMesh()
	{
		spk::TextureMesh3D::Builder builder;
		const auto a = builder.addVertex({{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}});
		const auto b = builder.addVertex({{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}});
		const auto c = builder.addVertex({{1.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}});
		const auto d = builder.addVertex({{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}});
		builder.addTriangle(a, c, b);
		builder.addTriangle(a, d, c);
		return std::move(builder).build();
	}

	[[nodiscard]] inline spk::Geometry::Mesh makeShadowMesh()
	{
		const auto source = makeSourceMesh();
		return spk::Geometry::Mesh::from(source, [](const spk::Texture3DVertex &vertex) {
			return vertex.position;
		});
	}
}
