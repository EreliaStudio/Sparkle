#pragma once

#include <optional>

#include "engine/voxel/chunk_coordinate.hpp"
#include "core/threading/task.hpp"

namespace spk::World
{
	template <typename TChunk>
	class ChunkRequester
	{
	public:
		using Result = std::optional<TChunk>;
		using Answer = typename Task<Result>::Answer;

		virtual ~ChunkRequester() = default;

		[[nodiscard]] virtual Answer request(const ChunkCoordinate &coordinate) = 0;
	};
}
