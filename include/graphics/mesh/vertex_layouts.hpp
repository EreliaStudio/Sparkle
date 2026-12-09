#pragma once

#include "graphics/opengl/vertex_layout.hpp"

namespace spk::MeshVertexLayout
{
	[[nodiscard]] const VertexLayout &color2D();
	[[nodiscard]] const VertexLayout &texture2D();
	[[nodiscard]] const VertexLayout &texture3D();
	[[nodiscard]] const VertexLayout &mesh3D();
	[[nodiscard]] const VertexLayout &shadow();
	[[nodiscard]] const VertexLayout &voxel();
}
