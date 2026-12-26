#pragma once

#include <cstddef>
#include <utility>

#include "core/geometry/geometric_mesh.hpp"
#include "core/geometry/mesh_3d.hpp"

namespace sparkle_test::collision
{
	// Visualize the exact indexed collision surface, with one flat normal
	// per triangle. Never regenerate a second approximation of a primitive.
	[[nodiscard]] inline spk::Mesh3D previewMesh(const spk::Geometry::Mesh &geometry)
	{
		spk::Mesh3D::Builder visual;
		const auto vertices = geometry.vertices();
		const auto indices = geometry.indices();
		for (std::size_t i = 0; i < indices.size(); i += 3)
		{
			const auto a = vertices[indices[i]], b = vertices[indices[i + 1]], c = vertices[indices[i + 2]];
			const auto cross = (b - a).cross(c - a);
			const auto length = static_cast<float>(cross.length());
			const auto normal = length == 0 ? spk::Vector3{} : cross / spk::Vector3{length, length, length};
			visual.addIndex(visual.addVertex({a, normal}));
			visual.addIndex(visual.addVertex({b, normal}));
			visual.addIndex(visual.addVertex({c, normal}));
		}
		return std::move(visual).build();
	}
}
