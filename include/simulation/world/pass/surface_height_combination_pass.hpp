#pragma once

#include "simulation/world/height_map.hpp"
#include "simulation/world/pass/surface_pass.hpp"
#include "simulation/world/surface_biome.hpp"

namespace spk::World
{
	template <typename TChunk, typename TGenerationData, std::size_t TCapacity = 4>
	class SurfaceHeightCombinationPass : public SurfacePass<TChunk, TGenerationData>
	{
	public:
		using InfluenceGrid = SurfaceBiome::Influence::Grid<TCapacity>;
		using Grid = HeightMap::Grid;
		enum class Combination
		{
			Weighted,
			Dominant
		};

	private:
		Combination _combination;

	protected:
		virtual const InfluenceGrid &_influenceGrid(const spk::Vector2Int &coordinate, const TGenerationData &data) = 0;
		virtual void _storeHeightMap(const spk::Vector2Int &coordinate, TGenerationData &data, Grid::Lease grid) = 0;

	public:
		explicit SurfaceHeightCombinationPass(Combination combination = Combination::Weighted) :
			_combination(combination)
		{
			if (combination != Combination::Weighted && combination != Combination::Dominant)
			{
				throw spk::Exception("Unknown biome height combination");
			}
		}

	protected:
		using Context = typename spk::World::Generator<TChunk, TGenerationData>::Context;
		std::uint64_t mask() const override
		{
			return 2;
		}
		std::uint64_t dependencyMask() const override
		{
			return 1;
		}
		spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &coordinate, Context &context) override
		{
			compute(coordinate, context.data());
			co_return;
		}

	public:
		void compute(const spk::Vector2Int &coordinate, TGenerationData &data)
		{
			const auto &influences = _influenceGrid(coordinate, data);
			const auto &config = influences.configuration();
			auto grid = Grid::obtain({config.size, config.scale}, influences.worldOrigin());
			const auto layout = grid->sampleSize();
			for (std::uint32_t z = 0; z < layout.y; ++z)
			{
				for (std::uint32_t x = 0; x < layout.x; ++x)
				{
					double height = 0.0;
					bool found = false;
					const auto position = grid->worldOrigin() + grid->localPosition({x, z});
					const auto &cell = influences.sample({x, z});
					if (_combination == Combination::Dominant)
					{
						const auto *winner = cell.dominant();
						if (winner != nullptr)
						{
							height = winner->groundHeight(position);
							found = true;
						}
					}
					else
					{
						for (const auto &influence : cell)
						{
							if (influence.biome != nullptr && influence.weight > 0.0f)
							{
								const float value = influence.biome->groundHeight(position);
								if (!std::isfinite(value))
								{
									throw spk::Exception("Biome returned a non-finite height");
								}
								height += static_cast<double>(influence.weight) * value;
								found = true;
							}
						}
					}
					if (!found || !std::isfinite(static_cast<float>(height)))
					{
						throw spk::Exception("Biome height combination has no usable result");
					}
					grid->sample({x, z}) = static_cast<float>(height);
				}
			}
			_storeHeightMap(coordinate, data, std::move(grid));
		}
	};
}
