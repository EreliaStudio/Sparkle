#pragma once

#include "simulation/world/pass/surface_biome_distribution_pass.hpp"
#include "simulation/world/pass/surface_height_combination_pass.hpp"
#include "simulation/world/voxel/biome_generation_data.hpp"
#include "simulation/world/voxel/pass/prefab_pass.hpp"
#include "simulation/world/voxel/pass/strata_application_pass.hpp"
#include "simulation/world/voxel/pass/strata_generation_pass.hpp"

namespace spk::World::Voxel
{
	// Voxel pipeline foundation. A concrete generator registers its own distribution pass
	// followed by the height combination, strata generation and application passes.
	template <typename TChunk, std::size_t TCapacity>
	class Biome::Generator : public spk::World::Generator<TChunk, Biome::GenerationData<TCapacity>>
	{
	public:
		using Data = Biome::GenerationData<TCapacity>;
		using Context = typename spk::World::Generator<TChunk, Data>::Context;
		using PrefabDistributionPass = PrefabDistribution::DistributionPass<TChunk, Data>;
		using PrefabNeighborhoodPass = PrefabDistribution::NeighborhoodPass<TChunk, Data>;
		using PrefabApplicationPass = PrefabDistribution::ApplicationPass<TChunk, Data>;
		using SurfacePass = spk::World::SurfacePass<TChunk, Data>;
		using ColumnData = typename Data::Column;
		using InfluenceGrid = typename ColumnData::InfluenceGrid;
		using Cell = typename InfluenceGrid::Cell;
		using HeightCombination = typename spk::World::SurfaceHeightCombinationPass<TChunk, Data, TCapacity>::Combination;
		using BiomeSelection = typename Strata::GenerationPass<TChunk, Data, TCapacity>::Selection;

	protected:
		template <typename TDistributionData>
		using DistributionBase = spk::World::SurfaceBiomeDistributionPass<TChunk, Data, TDistributionData, TCapacity>;
		using CombinationBase = spk::World::SurfaceHeightCombinationPass<TChunk, Data, TCapacity>;
		using StrataBase = Strata::GenerationPass<TChunk, Data, TCapacity>;
		using ApplicationBase = Strata::ApplicationPass<TChunk, Data>;

		// Concrete recipes implement the distribution hooks; this adapter handles storage.
		template <typename TDistributionData>
		class DistributionPass : public DistributionBase<TDistributionData>
		{
		protected:
			spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &coordinate, Context &context) override
			{
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
				spk::Profiler::TimeMeasurement::Scope scope(context.data().profiler().timeMeasurement("Biome distribution"));
#endif
				this->compute(coordinate, context.data());
				co_return;
			}

			const spk::World::Biome::Registry *_biomeRegistry(const Data &data) const override
			{
				return data.world().biomeRegistry;
			}

			void _storeInfluenceGrid(const spk::Vector2Int &coordinate, Data &data, typename InfluenceGrid::Lease grid) override
			{
				data.column(coordinate).influences = std::move(grid);
			}
		};

		class CombinationPass : public CombinationBase
		{
		public:
			using CombinationBase::CombinationBase;

		protected:
			spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &coordinate, Context &context) override
			{
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
				spk::Profiler::TimeMeasurement::Scope scope(context.data().profiler().timeMeasurement("Height combination"));
#endif
				this->compute(coordinate, context.data());
				co_return;
			}

			const InfluenceGrid &_influenceGrid(const spk::Vector2Int &coordinate, const Data &data) override
			{
				return *data.column(coordinate).influences;
			}
			void _storeHeightMap(const spk::Vector2Int &coordinate, Data &data, spk::World::HeightMap::Grid::Lease grid) override
			{
				data.column(coordinate).heights = std::move(grid);
			}
		};

		class StrataGeneration : public StrataBase
		{
		public:
			using StrataBase::StrataBase;

		protected:
			spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &coordinate, Context &context) override
			{
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
				spk::Profiler::TimeMeasurement::Scope scope(context.data().profiler().timeMeasurement("Strata generation"));
#endif
				this->compute(coordinate, context.data());
				co_return;
			}

			const InfluenceGrid &_influenceGrid(const spk::Vector2Int &coordinate, const Data &data) override
			{
				return *data.column(coordinate).influences;
			}

			const spk::World::HeightMap::Grid &_heightMap(const spk::Vector2Int &coordinate, const Data &data) override
			{
				return *data.column(coordinate).heights;
			}

			void _storeStrataGrid(const spk::Vector2Int &coordinate, Data &data, Strata::Grid::Lease grid) override
			{
				data.column(coordinate).strata = std::move(grid);
			}
		};

		class Application : public ApplicationBase
		{
		protected:
			spk::Task<void>::Routine apply(const spk::World::ChunkCoordinate &coordinate, Context &context) override
			{
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
				spk::Profiler::TimeMeasurement::Scope scope(context.data().profiler().timeMeasurement("Strata application"));
#endif
				this->compute(coordinate, context.data());
				co_return;
			}

			spk::Voxel::Volume::Builder &_builder(const spk::World::ChunkCoordinate &coordinate, Data &data) override
			{
				return data.chunk(coordinate).builder;
			}

			const Strata::Grid &_strataGrid(const spk::World::ChunkCoordinate &coordinate, const Data &data) override
			{
				return *data.column(coordinate).strata;
			}
		};

		Generator() = default;

		bool _prepareGenerationData(const spk::World::ChunkCoordinate &coordinate, Data &data) override
		{
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			spk::Profiler::TimeMeasurement::Scope scope(data.profiler().timeMeasurement("Prepare chunk"));
#endif
			data.prepareChunk(coordinate, spk::Vector3UInt{TChunk::Size});
			return true;
		}

		TChunk _instantiateChunk(const spk::World::ChunkCoordinate &coordinate, Data &data) override
		{
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			spk::Profiler::TimeMeasurement::Scope scope(data.profiler().timeMeasurement("Build chunk"));
#endif
			TChunk chunk;
			chunk.setVolume(data.chunk(coordinate).builder.build());
			return chunk;
		}

		void _cleanGenerationData(const spk::World::ChunkCoordinate &coordinate, Data &data) noexcept override
		{
			data.cleanChunk(coordinate);
		}

	public:
		[[nodiscard]] spk::Profiler &profiler() noexcept
		{
			return this->_data().profiler();
		}

		void bind(const spk::Voxel::Definition::Registry *registry)
		{
			this->_configure([&](Data &data) {
				data.bind(registry);
			});
		}

		void configurePrefabs(std::uint64_t seed, std::optional<PrefabDistribution::Region> region = {})
		{
			this->_configure([&](Data &data) {
				data.configurePrefabs(seed, region);
			});
		}

		void bind(const spk::World::Biome::Registry *registry)
		{
			this->_configure([&](Data &data) {
				data.bind(registry);
			});
		}
	};
}
