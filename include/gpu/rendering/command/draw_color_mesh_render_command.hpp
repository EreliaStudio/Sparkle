#pragma once

#include "core/geometry/color_mesh_2d.hpp"
#include "gpu/opengl/mesh_buffer.hpp"
#include "gpu/rendering/render_command.hpp"

namespace spk
{
	class Program;

	class DrawColorMeshRenderCommand final : public RenderCommand
	{
	private:
		static Program &_sharedProgram();

		MeshBuffer _layout;

	public:
		explicit DrawColorMeshRenderCommand(ColorMesh2D mesh);
		void execute(RenderContext &) const override;
	};
}
