#pragma once

#include "graphics/opengl/index_buffer.hpp"
#include "graphics/opengl/vertex_array.hpp"
#include "graphics/opengl/vertex_buffer.hpp"

namespace spk
{
	class RenderContext;

	class MeshBuffer
	{
	private:
		VertexBuffer _vertexBuffer;
		IndexBuffer _indexBuffer;
		VertexArray _vertexArray;

	public:
		MeshBuffer();
		explicit MeshBuffer(const VertexLayout &layout, IndexBuffer::Type indexType = IndexBuffer::Type::UnsignedInt);
		MeshBuffer(const MeshBuffer &) = default;
		MeshBuffer(MeshBuffer &&) = default;
		~MeshBuffer() = default;

		MeshBuffer &operator=(const MeshBuffer &) = default;
		MeshBuffer &operator=(MeshBuffer &&) = default;

		void activate(RenderContext &context) const;
		void validate() noexcept;
		[[nodiscard]] VertexBuffer &vertexBuffer() noexcept;
		[[nodiscard]] const VertexBuffer &vertexBuffer() const noexcept;
		[[nodiscard]] IndexBuffer &indexBuffer() noexcept;
		[[nodiscard]] const IndexBuffer &indexBuffer() const noexcept;
	};
}
