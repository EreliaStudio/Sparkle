#include "gpu/rendering/command/draw_color_mesh_render_command.hpp"

#include <memory>
#include <utility>

#include "gpu/opengl/vertex_layouts.hpp"
#include "gpu/opengl/program.hpp"
#include "gpu/rendering/command/viewport_uniform_render_command.hpp"
#include "gpu/resources/resources.hpp"
#include "spk_gpu_resources.hpp"

namespace spk
{
	Program &DrawColorMeshRenderCommand::_sharedProgram()
	{
		static auto program = []() {
			auto result = std::make_unique<Program>(
				std::string(resources::gpu::text("shaders/draw_color_mesh.vert.glsl")),
				std::string(resources::gpu::text("shaders/draw_color_mesh.frag.glsl")));
			result->bindUniformBlock("ViewportData", ViewportUniformRenderCommand::MatrixUBOBindingPoint);
			result->validate();
			return result;
		}();
		return *program;
	}
	DrawColorMeshRenderCommand::DrawColorMeshRenderCommand(ColorMesh2D mesh) :
		_layout()
	{
		if (!mesh.empty())
		{
			_layout.vertexBuffer().setLayout(MeshVertexLayout::color2D());
			_layout.indexBuffer().setType(IndexBuffer::Type::UnsignedInt);
			_layout.vertexBuffer().bind(mesh.vertexBuffer());
			_layout.indexBuffer().bind(mesh.indexBuffer());
		}
	}
	void DrawColorMeshRenderCommand::execute(RenderContext &context) const
	{
		if (_layout.indexBuffer().count() == 0)
		{
			return;
		}
		auto &p = _sharedProgram();
		p.activate(context);
		_layout.activate(context);
		p.render(Program::Primitive::Triangles, IndexBuffer::Type::UnsignedInt, 0, _layout.indexBuffer().count());
	}
}
