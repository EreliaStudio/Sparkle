#include "graphics/opengl/mesh_buffer.hpp"

namespace spk
{
	MeshBuffer::MeshBuffer()
	{
		_vertexArray.setVertexBuffer(_vertexBuffer);
		_vertexArray.setIndexBuffer(_indexBuffer);
	}

	MeshBuffer::MeshBuffer(const VertexLayout &layout, IndexBuffer::Type indexType) :
		MeshBuffer()
	{
		_vertexBuffer.setLayout(layout);
		_indexBuffer.setType(indexType);
	}

	void MeshBuffer::activate(RenderContext &context) const
	{
		_vertexArray.activate(context);
	}

	void MeshBuffer::validate() noexcept
	{
		_vertexBuffer.validate();
		_indexBuffer.validate();
		_vertexArray.validate();
	}

	VertexBuffer &MeshBuffer::vertexBuffer() noexcept
	{
		return _vertexBuffer;
	}

	const VertexBuffer &MeshBuffer::vertexBuffer() const noexcept
	{
		return _vertexBuffer;
	}

	IndexBuffer &MeshBuffer::indexBuffer() noexcept
	{
		return _indexBuffer;
	}

	const IndexBuffer &MeshBuffer::indexBuffer() const noexcept
	{
		return _indexBuffer;
	}
}
