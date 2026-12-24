#pragma once

#include <atomic>
#include <cstdint>
#include <utility>

#include "core/container/byte_stream.hpp"

namespace spk
{
	// A published CPU mesh. Its address and buffer addresses remain stable.
	class MeshData
	{
	private:
		inline static std::atomic_uint64_t _nextIdentifier{1};

		const std::uint64_t _identifier = _nextIdentifier.fetch_add(1, std::memory_order_relaxed);
		ByteStream _vertices;
		ByteStream _indices;

	public:
		MeshData(ByteStream vertices, ByteStream indices) :
			_vertices(std::move(vertices)),
			_indices(std::move(indices))
		{
		}

		MeshData(const MeshData &) = delete;
		MeshData &operator=(const MeshData &) = delete;

		[[nodiscard]] std::uint64_t identifier() const noexcept
		{
			return _identifier;
		}

		[[nodiscard]] const ByteStream &vertexBuffer() const noexcept
		{
			return _vertices;
		}

		[[nodiscard]] const ByteStream &indexBuffer() const noexcept
		{
			return _indices;
		}
	};
}
