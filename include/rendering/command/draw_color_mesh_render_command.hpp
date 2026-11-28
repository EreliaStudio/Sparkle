#pragma once

#include "geometry/color_mesh_2d.hpp"
#include "graphics/opengl/layout_buffer.hpp"
#include "rendering/render_command.hpp"

namespace spk
{
	class Program;

	class DrawColorMeshRenderCommand final : public RenderCommand
	{
	private:
		static Program &_sharedProgram();

		LayoutBuffer _layout;

	public:
		explicit DrawColorMeshRenderCommand(ColorMesh2D mesh);
		void execute(RenderContext &) const override;
	};
}
