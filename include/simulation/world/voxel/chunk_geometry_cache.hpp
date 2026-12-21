#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "contract/life_cycle.hpp"
#include "simulation/voxel/geometry.hpp"
#include "simulation/voxel/occlusion/cache.hpp"
#include "simulation/world/chunk_collection.hpp"
#include "simulation/world/voxel/chunk.hpp"
#include "simulation/world/voxel/chunk_mesher.hpp"

namespace spk::World::Voxel
{
	// A chunk edition or replacement changes the edited chunk and every face
	// neighbor, because boundary faces are occluded against adjacent chunks.
	inline void markChunkNeighborhoodDirty(std::set<ChunkCoordinate> &dirty, const ChunkCoordinate &coordinate)
	{
		dirty.insert(coordinate);
		constexpr auto Min = std::numeric_limits<std::int32_t>::min();
		constexpr auto Max = std::numeric_limits<std::int32_t>::max();
		if (coordinate.x > Min)
		{
			dirty.insert({coordinate.x - 1, coordinate.y, coordinate.z});
		}
		if (coordinate.x < Max)
		{
			dirty.insert({coordinate.x + 1, coordinate.y, coordinate.z});
		}
		if (coordinate.y > Min)
		{
			dirty.insert({coordinate.x, coordinate.y - 1, coordinate.z});
		}
		if (coordinate.y < Max)
		{
			dirty.insert({coordinate.x, coordinate.y + 1, coordinate.z});
		}
		if (coordinate.z > Min)
		{
			dirty.insert({coordinate.x, coordinate.y, coordinate.z - 1});
		}
		if (coordinate.z < Max)
		{
			dirty.insert({coordinate.x, coordinate.y, coordinate.z + 1});
		}
	}
}

namespace spk::World::Voxel
{
	// Bakes every dirty chunk once and keeps the result available to headless
	// collision and graphical rendering. It only produces Voxel::Geometry and
	// never creates colliders: graphical rendering may share it with or without
	// Chunk::CollisionSystem. Destroying the collection root or the cache
	// releases the cache's subscriptions. Not thread-safe: callers serialize
	// synchronize() and find().
	template <std::int32_t SX, std::int32_t SY, std::int32_t SZ>
	class Chunk<SX, SY, SZ>::GeometryCache
	{
	public:
		using ChunkType = Chunk<SX, SY, SZ>;
		using Collection = World::ChunkCollection<ChunkType>;
		using Coordinate = World::ChunkCoordinate;

		struct Statistics
		{
			std::size_t chunks = 0;
			std::size_t voxels = 0;
			std::size_t opaqueTriangles = 0;
			std::size_t translucentTriangles = 0;
			std::size_t collisionTriangles = 0;
			std::chrono::nanoseconds meshingTime{0};
		};

	private:
		Collection *_collection = nullptr;
		std::optional<spk::Voxel::Definition::Registry> _definitions;
		typename Collection::EditionContract _edition;
		LifeCycle::DestructionContract _collectionDestruction;
		std::set<Coordinate> _dirty;
		std::map<Coordinate, spk::Voxel::Geometry> _geometries;
		spk::Voxel::Occlusion::Cache _occlusionCache;
		Statistics _lastStatistics;

		void _mark(const Coordinate &coordinate)
		{
			markChunkNeighborhoodDirty(_dirty, coordinate);
		}

		void _unbind() noexcept
		{
			_collectionDestruction.resign();
			_edition.resign();
			_dirty.clear();
			_geometries.clear();
			_occlusionCache.clear();
			_definitions.reset();
			_collection = nullptr;
		}

	public:
		GeometryCache(Collection &collection, const spk::Voxel::Definition::Registry &definitions) :
			_collection(&collection),
			_definitions(definitions)
		{
			_edition = collection.subscribeToChunkEdition([this](const Coordinate &coordinate) {
				_mark(coordinate);
			});
			_collectionDestruction = collection.root().subscribeToDestruction([this]() {
				_unbind();
			});
			for (const auto &[coordinate, entry] : collection)
			{
				(void)entry;
				_mark(coordinate);
			}
		}

		~GeometryCache()
		{
			_unbind();
		}

		GeometryCache(const GeometryCache &) = delete;
		GeometryCache &operator=(const GeometryCache &) = delete;

		[[nodiscard]] Collection *collection() const noexcept
		{
			return _collection;
		}

		[[nodiscard]] bool isBound() const noexcept
		{
			return _collection != nullptr;
		}

		// Coordinates awaiting a bake, including absent face neighbors that
		// only need their cached geometry dropped.
		[[nodiscard]] std::size_t pendingChunks() const noexcept
		{
			return _dirty.size();
		}

		// Bakes dirty loaded chunks, drops cached geometry of removed chunks
		// and returns the number of baked chunks. Removals raise no collection
		// edition event, so they are detected here: without pending editions, a
		// different cached and collection size is the only possible change.
		std::size_t synchronize()
		{
			if (_collection == nullptr)
			{
				return 0;
			}
			if (_dirty.empty() && _geometries.size() == _collection->size())
			{
				return 0;
			}
			std::vector<Coordinate> removed;
			for (const auto &[coordinate, geometry] : _geometries)
			{
				(void)geometry;
				if (!_collection->contains(coordinate))
				{
					removed.push_back(coordinate);
				}
			}
			for (const Coordinate &coordinate : removed)
			{
				_geometries.erase(coordinate);
				_mark(coordinate);
			}
			if (_dirty.empty())
			{
				return 0;
			}
			Statistics next;
			const auto work = std::exchange(_dirty, {});
			for (const Coordinate &coordinate : work)
			{
				const ChunkType *chunk = nullptr;
				if (!_collection->tryGet(coordinate, chunk))
				{
					_geometries.erase(coordinate);
					continue;
				}
				Mesher mesher(*_collection, coordinate);
				mesher.attachCache(_occlusionCache);
				const auto start = std::chrono::steady_clock::now();
				spk::Voxel::Geometry geometry = mesher.bake(chunk->volume(), *_definitions);
				next.meshingTime += std::chrono::duration_cast<std::chrono::nanoseconds>(
					std::chrono::steady_clock::now() - start);
				++next.chunks;
				next.voxels += static_cast<std::size_t>(SX) * SY * SZ;
				next.opaqueTriangles += geometry.opaqueMesh().indexCount() / 3;
				next.translucentTriangles += geometry.transparentMesh().indexCount() / 3;
				next.collisionTriangles += geometry.depthMesh().indexCount() / 3;
				_geometries.insert_or_assign(coordinate, std::move(geometry));
			}
			_lastStatistics = next;
			return next.chunks;
		}

		// Returns the geometry baked by the most recent synchronize() for this
		// coordinate, or nullptr when the chunk has no cached geometry.
		[[nodiscard]] const spk::Voxel::Geometry *find(const Coordinate &coordinate) const noexcept
		{
			const auto found = _geometries.find(coordinate);
			return found == _geometries.end() ? nullptr : &found->second;
		}

		// Statistics of the most recent synchronize() that processed work.
		[[nodiscard]] const Statistics &lastStatistics() const noexcept
		{
			return _lastStatistics;
		}
	};
}
