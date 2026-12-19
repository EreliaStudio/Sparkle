#pragma once

#include "engine/rendering/render_command.hpp"
#include "geometry/color_mesh_2d.hpp"
#include "graphics/opengl/mesh_buffer.hpp"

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
