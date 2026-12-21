#pragma once

#include "simulation/voxel/volume.hpp"
#include "simulation/world/generator.hpp"
#include "simulation/world/voxel/strata.hpp"

namespace spk::World::Voxel
{
	template <typename TChunk, typename TGenerationData>
	class Strata::ApplicationPass : public World::Generator<TChunk, TGenerationData>::Pass
	{
	protected:
		virtual spk::Voxel::Volume::Builder &_builder(const World::ChunkCoordinate &coordinate, TGenerationData &data) = 0;
		virtual const Strata::Grid &_strataGrid(const World::ChunkCoordinate &coordinate, const TGenerationData &data) = 0;

	public:
		using Context = typename spk::World::Generator<TChunk, TGenerationData>::Context;
		std::uint64_t mask() const override
		{
			return 8;
		}
		std::uint64_t dependencyMask() const override
		{
			return 4;
		}
		spk::Task<void>::Routine apply(const World::ChunkCoordinate &coordinate, Context &context) override
		{
			compute(coordinate, context.data());
			co_return;
		}

	public:
		void compute(const World::ChunkCoordinate &coordinate, TGenerationData &data)
		{
			auto &builder = _builder(coordinate, data);
			const auto &strata = _strataGrid(coordinate, data);
			const auto origin = TChunk::chunkCoordinateToWorld(coordinate);
			const spk::Vector2UInt size{static_cast<std::uint32_t>(TChunk::Size.x), static_cast<std::uint32_t>(TChunk::Size.z)};
			if (strata.size() != size)
			{
				throw spk::Exception("Voxel strata grid does not match the chunk footprint");
			}

			for (auto &&[position, instance] : strata)
			{
				if (!instance)
				{
					throw spk::Exception("Missing voxel stratum instance");
				}
				instance->visitRanges(origin.y, static_cast<std::uint32_t>(TChunk::Size.y), [&](std::uint32_t begin, std::uint32_t end, std::uint32_t id) {
					for (auto y = begin; y < end; ++y)
					{
						builder.set({position.x, y, position.y}, id);
					}
				});
			}
		}
	};
}
