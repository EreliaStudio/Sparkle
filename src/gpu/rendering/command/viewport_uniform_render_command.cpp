#include "gpu/rendering/command/viewport_uniform_render_command.hpp"

#include <stdexcept>

#include "gpu/opengl/uniform_buffer.hpp"
#include "gpu/rendering/render_context.hpp"

namespace spk
{

	ViewportUniformRenderCommand::ViewportUniformRenderCommand(const Rect2D &viewport)
	{
		if (viewport.width == 0 || viewport.height == 0)
		{
			throw std::invalid_argument("ViewportUniformRenderCommand viewport cannot be empty");
		}
		_matrix = Matrix4x4::ortho(0.0f, static_cast<float>(viewport.width), static_cast<float>(viewport.height), 0.0f);
	}

	void ViewportUniformRenderCommand::execute(RenderContext &context) const
	{
		static thread_local UniformBuffer buffer(MatrixUBOBindingPoint, sizeof(Matrix4x4));
		ByteStream::Writer writer(sizeof(Matrix4x4));
		writer << _matrix;
		buffer.bind(std::move(writer).build());
		buffer.activate(context);
	}
}
