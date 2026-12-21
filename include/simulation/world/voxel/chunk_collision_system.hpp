#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <utility>

#include "base/exception.hpp"
#include "contract/life_cycle.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/entity3d.hpp"
#include "simulation/physics/physics_component3d.hpp"
#include "simulation/system.hpp"
#include "simulation/voxel/geometry.hpp"
#include "simulation/world/chunk_collection.hpp"
#include "simulation/world/voxel/chunk.hpp"
#include "simulation/world/voxel/chunk_geometry_cache.hpp"

namespace spk::World::Voxel
{
	// Opt-in: no MeshCollider, contact cooking or collider indexing exists for
	// chunks unless this system is added to an engine and bound. A game that
	// only renders chunks or answers cell questions from Chunk::volume() never
	// needs it. Once bound, keeps one MeshCollider per chunk entity bound to
	// that chunk's baked depth mesh: each engine update synchronizes the shared
	// geometry cache and rebinds the colliders of edited chunks and their face
	// neighbors. Register this system after systems that add or edit chunks and
	// before PhysicsSystem3D so chunks available at the start of an update
	// collide during that same update.
	template <std::int32_t SX, std::int32_t SY, std::int32_t SZ>
	class Chunk<SX, SY, SZ>::CollisionSystem : public spk::System
	{
	public:
		using ChunkType = Chunk<SX, SY, SZ>;
		using Collection = World::ChunkCollection<ChunkType>;
		using Coordinate = World::ChunkCoordinate;
		using GeometryCache = typename ChunkType::GeometryCache;

		struct Statistics
		{
			std::size_t chunks = 0;
			std::size_t voxels = 0;
			std::size_t collisionTriangles = 0;
			std::chrono::nanoseconds meshingTime{0};
		};

	private:
		struct Tracked
		{
			Entity3D *entity;
			LifeCycle::DestructionContract destruction;
			bool ownsCollider;
		};

		Collection *_collection = nullptr;
		std::shared_ptr<GeometryCache> _geometry;
		typename Collection::EditionContract _edition;
		LifeCycle::DestructionContract _collectionDestruction;
		std::map<Coordinate, Tracked> _tracked;
		std::set<Coordinate> _dirty;
		Collider::GroupMask _groups = spk::PhysicsComponent3D::PhysicsMask;
		Statistics _lastStatistics;

		void _mark(const Coordinate &coordinate)
		{
			markChunkNeighborhoodDirty(_dirty, coordinate);
		}

		void _track()
		{
			std::set<Coordinate> present;
			for (auto &[coordinate, entry] : *_collection)
			{
				present.insert(coordinate);
				auto found = _tracked.find(coordinate);
				if (found != _tracked.end() && found->second.entity == &entry.entity() && found->second.destruction.isValid())
				{
					continue;
				}
				_tracked.erase(coordinate);
				const bool ownsCollider = entry.entity().template getComponent<spk::MeshCollider>() == nullptr;
				auto destruction = entry.entity().subscribeToDestruction([this, coordinate]() {
					_mark(coordinate);
				});
				_tracked.emplace(coordinate, Tracked{&entry.entity(), std::move(destruction), ownsCollider});
			}
			for (auto it = _tracked.begin(); it != _tracked.end();)
			{
				if (!present.contains(it->first))
				{
					it = _tracked.erase(it);
				}
				else
				{
					++it;
				}
			}
		}

	public:
		CollisionSystem() :
			spk::System("Voxel chunk collision")
		{
		}

		~CollisionSystem() override
		{
			unbind();
		}

		CollisionSystem(const CollisionSystem &) = delete;
		CollisionSystem &operator=(const CollisionSystem &) = delete;

		// The cache is shared ownership so that rendering can consume the same
		// baked geometry. A caller-supplied MeshCollider already attached to a
		// chunk entity is rebound and retained on unbind; colliders created by
		// this system are removed again on unbind.
		void bind(
			Collection &collection,
			std::shared_ptr<GeometryCache> geometry,
			spk::Collider::GroupMask groups = spk::PhysicsComponent3D::PhysicsMask)
		{
			if (_collection != nullptr)
			{
				throw spk::Exception("Voxel chunk collision system is already bound");
			}
			if (engine() == nullptr || collection.engine() != engine())
			{
				throw spk::Exception("Voxel chunk collision requires a collection attached to the same Engine");
			}
			if (!geometry || !geometry->isBound() || geometry->collection() != &collection)
			{
				throw spk::Exception("Voxel chunk collision requires a geometry cache bound to the same collection");
			}
			_collection = &collection;
			_geometry = std::move(geometry);
			_groups = groups;
			_edition = collection.subscribeToChunkEdition([this](const Coordinate &coordinate) {
				_mark(coordinate);
			});
			_collectionDestruction = collection.root().subscribeToDestruction([this]() {
				unbind();
			});
			for (const auto &[coordinate, entry] : collection)
			{
				(void)entry;
				_mark(coordinate);
			}
		}

		void unbind()
		{
			_collectionDestruction.resign();
			_edition.resign();
			for (auto &[coordinate, tracked] : _tracked)
			{
				(void)coordinate;
				if (tracked.ownsCollider && tracked.destruction.isValid())
				{
					if (auto *collider = tracked.entity->template getComponent<spk::MeshCollider>(); collider != nullptr)
					{
						tracked.entity->removeComponent(*collider);
					}
				}
			}
			_tracked.clear();
			_dirty.clear();
			_geometry.reset();
			_collection = nullptr;
		}

		[[nodiscard]] bool isBound() const noexcept
		{
			return _collection != nullptr;
		}

		[[nodiscard]] Collection *collection() const noexcept
		{
			return _collection;
		}

		void attach(spk::Simulation *next) override
		{
			if (next != engine())
			{
				unbind();
			}
			spk::System::attach(next);
		}

		void synchronize()
		{
			if (_collection == nullptr || _dirty.empty())
			{
				return;
			}
			if (_collection->engine() != engine())
			{
				throw spk::Exception("Voxel chunk collision collection is no longer attached to this Engine");
			}
			_track();
			Statistics next;
			const auto work = std::exchange(_dirty, {});
			const auto start = std::chrono::steady_clock::now();
			_geometry->synchronize();
			next.meshingTime += std::chrono::duration_cast<std::chrono::nanoseconds>(
				std::chrono::steady_clock::now() - start);
			for (const Coordinate &coordinate : work)
			{
				const auto found = _tracked.find(coordinate);
				if (found == _tracked.end())
				{
					continue;
				}
				const spk::Voxel::Geometry *geometry = _geometry->find(coordinate);
				if (geometry == nullptr)
				{
					continue;
				}
				Entity3D &entity = *found->second.entity;
				spk::MeshCollider *collider = entity.getComponent<spk::MeshCollider>();
				if (collider == nullptr)
				{
					collider = &entity.addComponent<spk::MeshCollider>();
					found->second.ownsCollider = true;
				}
				collider->setGroupMask(_groups);
				collider->bind(geometry->depthMesh());
				++next.chunks;
				next.voxels += static_cast<std::size_t>(SX) * SY * SZ;
				next.collisionTriangles += geometry->depthMesh().indexCount() / 3;
			}
			_lastStatistics = next;
		}

		// Statistics of the most recent synchronize() that processed work.
		[[nodiscard]] const Statistics &lastStatistics() const noexcept
		{
			return _lastStatistics;
		}

	protected:
		void _updateState(UpdateContext &) override
		{
			synchronize();
		}
	};
}
