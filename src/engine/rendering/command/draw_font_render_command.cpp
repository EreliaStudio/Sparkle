#include "engine/rendering/command/draw_font_render_command.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

#include "engine/rendering/command/viewport_uniform_render_command.hpp"
#include "graphics/internal/resource.hpp"
#include "graphics/mesh/vertex_layouts.hpp"
#include "graphics/opengl/program.hpp"
#include "graphics/opengl/uniform_buffer.hpp"
#include "spk_gpu_resources.hpp"

namespace spk
{
	Program &DrawFontRenderCommand::_sharedProgram()
	{
		static auto program = []() {
			auto result = std::make_unique<Program>(
				std::string(resources::gpu::text("shaders/draw_font.vert.glsl")),
				std::string(resources::gpu::text("shaders/draw_font.frag.glsl")));
			result->bindUniformBlock("ViewportData", ViewportUniformRenderCommand::MatrixUBOBindingPoint);
			result->bindUniformBlock("FontRenderData", FontDataUBOBindingPoint);
			result->bindSampler("uAtlas", AtlasSamplerBindingPoint);
			result->validate();
			return result;
		}();
		return *program;
	}
	DrawFontRenderCommand::DrawFontRenderCommand(Texture::Handle atlas, TextureMesh2D mesh, Color glyphColor, Color outlineColor, float threshold) :
		_layout(),
		_data{glyphColor, outlineColor, threshold, {}},
		_sampler(AtlasSamplerBindingPoint)
	{
		if (!mesh.empty())
		{
			_layout.vertexBuffer().setLayout(MeshVertexLayout::texture2D());
			_layout.indexBuffer().setType(IndexBuffer::Type::UnsignedInt);
			_layout.vertexBuffer().bind(mesh.vertexBuffer());
			_layout.indexBuffer().bind(mesh.indexBuffer());
		}
		if (!atlas)
		{
			throw std::invalid_argument("DrawFontRenderCommand atlas cannot be null");
		}
		_sampler.setTexture(std::move(atlas));
		_sampler.validate();
	}

	DrawFontRenderCommand::DrawFontRenderCommand(const Font::Atlas *atlas, TextureMesh2D mesh, Color glyphColor, Color outlineColor, float threshold) :
		DrawFontRenderCommand(atlas ? atlas->handle() : Texture::Handle{}, std::move(mesh), glyphColor, outlineColor, threshold)
	{
	}
	void DrawFontRenderCommand::execute(RenderContext &context) const
	{
		if (_layout.indexBuffer().count() == 0)
		{
			return;
		}
		static thread_local UniformBuffer b(FontDataUBOBindingPoint, sizeof(FontRenderData));
		ByteStream::Writer writer(sizeof(FontRenderData));
		writer << _data;
		b.bind(std::move(writer).build());
		b.activate(context);
		auto &p = _sharedProgram();
		p.activate(context);
		_sampler.activate(context);
		_layout.activate(context);
		p.render(Program::Primitive::Triangles, IndexBuffer::Type::UnsignedInt, 0, _layout.indexBuffer().count());
	}
}
