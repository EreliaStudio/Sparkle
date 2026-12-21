#pragma once

#include <cstdint>

#include "simulation/world/height_map.hpp"
#include "simulation/world/pass/surface_pass.hpp"
#include "simulation/world/voxel/strata.hpp"

namespace spk::World::Voxel
{
	template <typename TChunk, typename TGenerationData, std::size_t TCapacity>
	class Strata::GenerationPass : public World::SurfacePass<TChunk, TGenerationData>
	{
	public:
		using InfluenceGrid = World::SurfaceBiome::Influence::Grid<TCapacity>;
		using Grid = Strata::Grid;

		enum class Selection
		{
			Dominant,
			Weighted
		};

	private:
		Selection _selection;
		std::uint32_t _seed;

		// Stateless integer mixing: independent of scheduling, chunk height and float precision.
		[[nodiscard]] static std::uint64_t _mix(std::uint64_t value) noexcept
		{
			value += 0x9e3779b97f4a7c15ULL;
			value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
			value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
			return value ^ (value >> 31);
		}

		template <typename TCell>
		[[nodiscard]] const World::SurfaceBiome *_selectBiome(const TCell &cell, std::uint64_t x, std::uint64_t z) const
		{
			if (_selection == Selection::Dominant)
			{
				return cell.dominant();
			}

			double total = 0.0;
			const World::SurfaceBiome *single = nullptr;
			std::size_t count = 0;
			for (const auto &influence : cell)
			{
				if (influence.biome != nullptr && influence.weight > 0.0f)
				{
					total += influence.weight;
					single = influence.biome;
					++count;
				}
			}
			if (total <= 0.0)
			{
				return nullptr;
			}

			if (count == 1)
			{
				return single;
			}
			const auto hash = _mix(_mix(x) ^ _mix(z ^ 0xd1b54a32d192ed03ULL) ^ _mix(_seed));
			const double target = static_cast<double>(hash >> 11) * (1.0 / 9007199254740992.0) * total;
			double cumulative = 0.0;
			const World::SurfaceBiome *last = nullptr;
			for (const auto &influence : cell)
			{
				if (influence.biome != nullptr && influence.weight > 0.0f)
				{
					last = influence.biome;
					cumulative += influence.weight;
					if (target < cumulative)
					{
						return last;
					}
				}
			}
			return last;
		}

		[[nodiscard]] const Biome *_selectedBiome(const InfluenceGrid &influences, const spk::Vector2 &position, std::uint64_t x, std::uint64_t z) const
		{
			const auto *cell = influences.alignedSample(position);
			const auto *biome = dynamic_cast<const Biome *>(cell ? _selectBiome(*cell, x, z) : _selectBiome(influences.interpolate(position), x, z));
			if (biome == nullptr)
			{
				throw spk::Exception("Voxel strata require a selected voxel biome");
			}
			return biome;
		}

	public:
		explicit GenerationPass(Selection selection = Selection::Dominant, std::uint32_t seed = 0) :
			_selection(selection),
			_seed(seed)
		{
			if (selection != Selection::Dominant && selection != Selection::Weighted)
			{
				throw spk::Exception("Unknown voxel biome selection");
			}
		}

	protected:
		virtual const InfluenceGrid &_influenceGrid(const spk::Vector2Int &coordinate, const TGenerationData &data) = 0;
		virtual const World::HeightMap::Grid &_heightMap(const spk::Vector2Int &coordinate, const TGenerationData &data) = 0;
		virtual void _storeStrataGrid(const spk::Vector2Int &coordinate, TGenerationData &data, Grid::Lease grid) = 0;

		using Context = typename spk::World::Generator<TChunk, TGenerationData>::Context;
		std::uint64_t mask() const override
		{
			return 4;
		}
		std::uint64_t dependencyMask() const override
		{
			return 3;
		}
		spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &coordinate, Context &context) override
		{
			compute(coordinate, context.data());
			co_return;
		}

	public:
		// Lightweight query used by prefab placement. Resolve the same selected
		// biome and final height without allocating or storing underground layers.
		[[nodiscard]] std::optional<std::int64_t> surfaceAt(const spk::Vector2Int &coordinate, const TGenerationData &data, const spk::Vector2UInt &position)
		{
			const auto &influences = _influenceGrid(coordinate, data);
			const auto &heights = _heightMap(coordinate, data);
			const auto origin = TChunk::chunkCoordinateToWorld({coordinate.x, 0, coordinate.y});
			const spk::Vector2 worldOrigin{static_cast<float>(origin.x), static_cast<float>(origin.z)};
			const spk::Vector2 localPosition{static_cast<float>(position.x), static_cast<float>(position.y)};
			const auto x = static_cast<std::uint64_t>(origin.x) + position.x;
			const auto z = static_cast<std::uint64_t>(origin.z) + position.y;
			const auto *biome = _selectedBiome(influences, localPosition, x, z);
			const double height = heights.interpolate(localPosition);
			if (!std::isfinite(height))
			{
				throw spk::Exception("Voxel terrain height must be finite");
			}
			// Keep material and thickness validation for every consulted position.
			biome->sampleStrata(worldOrigin + localPosition, [](const Biome::Layer &) {
			});
			if (biome->strata().empty())
			{
				return {};
			}
			const double surface = std::floor(height);
			if (surface < -0x1p63 || surface >= 0x1p63)
			{
				throw spk::Exception("Terrain surface exceeds integer world coordinates");
			}
			return static_cast<std::int64_t>(surface) + 1;
		}

		void compute(const spk::Vector2Int &coordinate, TGenerationData &data)
		{
			const auto &influences = _influenceGrid(coordinate, data);
			const auto &heights = _heightMap(coordinate, data);
			const spk::Vector2UInt size{static_cast<std::uint32_t>(TChunk::Size.x), static_cast<std::uint32_t>(TChunk::Size.z)};
			const auto origin = TChunk::chunkCoordinateToWorld({coordinate.x, 0, coordinate.y});
			const spk::Vector2 worldOrigin{static_cast<float>(origin.x), static_cast<float>(origin.z)};
			if (influences.configuration().size != size || heights.configuration().size != size ||
				influences.worldOrigin() != worldOrigin || heights.worldOrigin() != worldOrigin)
			{
				throw spk::Exception("Voxel surface grids do not match the chunk footprint");
			}

			auto grid = Grid::obtain(size);
			for (auto &&[position, instance] : *grid)
			{
				const spk::Vector2 localPosition{static_cast<float>(position.x), static_cast<float>(position.y)};
				const auto x = static_cast<std::uint64_t>(origin.x) + position.x;
				const auto z = static_cast<std::uint64_t>(origin.z) + position.y;
				const auto *biome = _selectedBiome(influences, localPosition, x, z);
				grid->resolve(instance, *biome, worldOrigin + localPosition, heights.interpolate(localPosition));
			}
			_storeStrataGrid(coordinate, data, std::move(grid));
		}
	};
}
