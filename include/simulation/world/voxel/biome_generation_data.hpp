#pragma once

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <utility>

#include "diagnostics/profiler.hpp"
#include "simulation/world/chunk_coordinate.hpp"
#include "simulation/world/generation_state.hpp"
#include "simulation/world/height_map.hpp"
#include "simulation/world/voxel/prefab_distribution.hpp"
#include "simulation/world/voxel/strata.hpp"

namespace spk::World::Voxel
{
	template <std::size_t TCapacity>
	class Biome::GenerationData
	{
	public:
		static constexpr std::size_t InfluenceCapacity = TCapacity;

		struct World
		{
			PrefabDistribution distribution;
			const spk::Voxel::Definition::Registry *voxelRegistry = nullptr;
			const spk::World::Biome::Registry *biomeRegistry = nullptr;
		};

		struct Column
		{
			using InfluenceGrid = spk::World::SurfaceBiome::Influence::Grid<TCapacity>;
			typename InfluenceGrid::Lease influences;
			spk::World::HeightMap::Grid::Lease heights;
			Strata::Grid::Lease strata;

			spk::World::GenerationState generation;
			using PlacementContainer = std::vector<spk::Voxel::Prefab::Placement>;
			PlacementContainer placements;
			std::vector<spk::Vector2Int> prefabSources;
		};

		struct Chunk
		{
			spk::Voxel::Volume::Builder builder;
		};

	private:
		using ColumnCollection = std::map<spk::Vector2Int, Column>;
		using ChunkCollection = std::map<spk::World::ChunkCoordinate, Chunk>;

		mutable std::mutex _mutex;
		World _world;
		spk::Profiler _profiler;
		ColumnCollection _columns;
		ChunkCollection _chunks;

	public:
		GenerationData() = default;

		[[nodiscard]] spk::Profiler &profiler() noexcept
		{
			return _profiler;
		}

		void configurePrefabs(std::uint64_t seed, std::optional<PrefabDistribution::Region> region)
		{
			const std::scoped_lock lock(_mutex);
			if (!_chunks.empty())
			{
				throw spk::Exception("Cannot configure prefabs during generation");
			}
			PrefabDistribution distribution(seed, region);
			distribution.bind(_world.biomeRegistry);
			_world.distribution = std::move(distribution);
			_columns.clear();
		}

		template <typename Registry>
		void bind(const Registry *registry)
		{
			const std::scoped_lock lock(_mutex);
			if (!_chunks.empty())
			{
				throw spk::Exception("Cannot bind a registry during generation");
			}
			if constexpr (std::same_as<Registry, spk::Voxel::Definition::Registry>)
			{
				_world.voxelRegistry = registry;
			}
			else
			{
				_world.distribution.bind(registry);
				_world.biomeRegistry = registry;
			}
			_columns.clear();
		}

		[[nodiscard]] const World &world() const noexcept
		{
			return _world;
		}

		void prepareChunk(const spk::World::ChunkCoordinate &coordinate, const spk::Vector3UInt &dimensions)
		{
			spk::Voxel::Volume::Builder builder(dimensions);
			const std::scoped_lock lock(_mutex);
			if (_chunks.contains(coordinate))
			{
				throw spk::Exception("Chunk generation is already active for this coordinate");
			}
			if (!_world.voxelRegistry || !_world.biomeRegistry)
			{
				throw spk::Exception("Voxel and biome registries must be bound for generation");
			}
			builder.bind(*_world.voxelRegistry);
			_columns.try_emplace(spk::Vector2Int{coordinate.x, coordinate.z});
			_chunks.try_emplace(coordinate, Chunk{std::move(builder)});
		}

		[[nodiscard]] Chunk &chunk(const spk::World::ChunkCoordinate &coordinate)
		{
			const std::scoped_lock lock(_mutex);
			return _chunks.at(coordinate);
		}

		[[nodiscard]] const Chunk &chunk(const spk::World::ChunkCoordinate &coordinate) const
		{
			const std::scoped_lock lock(_mutex);
			return _chunks.at(coordinate);
		}

		[[nodiscard]] Column &column(const spk::Vector2Int &coordinate)
		{
			const std::scoped_lock lock(_mutex);
			if (_chunks.empty())
			{
				throw spk::Exception("Column access requires active generation");
			}
			return _columns.try_emplace(coordinate).first->second;
		}
		[[nodiscard]] const Column &column(const spk::Vector2Int &coordinate) const
		{
			const std::scoped_lock lock(_mutex);
			return _columns.at(coordinate);
		}
		[[nodiscard]] Column &column(const spk::World::ChunkCoordinate &coordinate)
		{
			return const_cast<Column &>(std::as_const(*this).column(coordinate));
		}
		[[nodiscard]] const Column &column(const spk::World::ChunkCoordinate &coordinate) const
		{
			const std::scoped_lock lock(_mutex);
			if (!_chunks.contains(coordinate))
			{
				throw spk::Exception("Chunk generation is not active");
			}
			return _columns.at({coordinate.x, coordinate.z});
		}
		void cleanChunk(const spk::World::ChunkCoordinate &coordinate) noexcept
		{
			const std::scoped_lock lock(_mutex);
			_chunks.erase(coordinate);
		}

		[[nodiscard]] std::size_t activeChunkCount() const
		{
			const std::scoped_lock lock(_mutex);
			return _chunks.size();
		}

		[[nodiscard]] std::size_t columnCount() const
		{
			const std::scoped_lock lock(_mutex);
			return _columns.size();
		}

		void flush()
		{
			const std::scoped_lock lock(_mutex);
			if (!_chunks.empty())
			{
				throw spk::Exception("Cannot flush during generation");
			}
			_columns.clear();
		}
	};
}
