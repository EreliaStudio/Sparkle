#pragma once

#include "graphics/opengl/index_buffer.hpp"
#include "graphics/opengl/vertex_array.hpp"
#include "graphics/opengl/vertex_buffer.hpp"

namespace spk
{
	class RenderContext;

	class LayoutBuffer
	{
	private:
		VertexBuffer _vertexBuffer;
		IndexBuffer _indexBuffer;
		VertexArray _vertexArray;

	public:
		LayoutBuffer();
		LayoutBuffer(const LayoutBuffer &) = default;
		LayoutBuffer(LayoutBuffer &&) = default;
		~LayoutBuffer() = default;

		LayoutBuffer &operator=(const LayoutBuffer &) = default;
		LayoutBuffer &operator=(LayoutBuffer &&) = default;

		void activate(RenderContext &context) const;
		void validate() noexcept;
		[[nodiscard]] VertexBuffer &vertexBuffer() noexcept;
		[[nodiscard]] const VertexBuffer &vertexBuffer() const noexcept;
		[[nodiscard]] IndexBuffer &indexBuffer() noexcept;
		[[nodiscard]] const IndexBuffer &indexBuffer() const noexcept;
	};
}
