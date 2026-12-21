#pragma once

#include "simulation/services.hpp"
#include "simulation/world/chunk_requester.hpp"
#include "simulation/world/generator.hpp"
#include "threading/worker_pool.hpp"

namespace spk::World
{
	template <typename TChunk, typename TGenerationData>
	class LocalChunkRequester : public ChunkRequester<TChunk>
	{
	private:
		WorkerPool &_workerPool;
		Generator<TChunk, TGenerationData> &_generator;

	public:
		explicit LocalChunkRequester(Generator<TChunk, TGenerationData> &generator) :
			LocalChunkRequester(spk::services()->workerPool(), generator)
		{
		}

		LocalChunkRequester(WorkerPool &workerPool, Generator<TChunk, TGenerationData> &generator) :
			_workerPool(workerPool),
			_generator(generator)
		{
		}

		[[nodiscard]] typename ChunkRequester<TChunk>::Answer request(const ChunkCoordinate &coordinate) override
		{
			return _generator.generateAsync(_workerPool, coordinate);
		}
	};
}
