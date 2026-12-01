#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "collision/collision_system.hpp"
#include "collision/mesh_collider.hpp"
#include "design_pattern/life_cycle.hpp"
#include "engine/transform3d.hpp"
#include "geometry/bounds.hpp"
#include "world/voxel/chunk_mesher.hpp"

namespace spk::World::Voxel
{
	template <std::int32_t SX, std::int32_t SY, std::int32_t SZ>
	class Chunk<SX, SY, SZ>::GeometrySystem final : public spk::CollisionSystem::CoverageSource
	{
	public:
		using ChunkType = Chunk<SX, SY, SZ>;
		using Collection = World::ChunkCollection<ChunkType>;
		using Coordinate = World::ChunkCoordinate;

		enum class Products
		{
			PhysicalOnly,
			PhysicalAndVisual
		};

		struct Publication
		{
			spk::TriangleMesh physical;
			std::optional<spk::Voxel::Geometry> visual;
			std::uint64_t revision;
		};

		struct Statistics
		{
			std::size_t chunks = 0;
			std::size_t sharedMeshes = 0;
			std::chrono::nanoseconds bakeTime{0};
		};

	private:
		using Vector = spk::Geometry::Vector;
		using Bounds = spk::Geometry::AxisAlignedBox;

		// Reference coverage uses a conservative closed AABB supercover.
		// It deliberately prefers false incomplete results to false free space.
		class Snapshot final : public spk::CollisionSystem::Coverage
		{
		private:
			std::map<Coordinate, spk::Voxel::Volume> _ready;
			spk::Voxel::Definition::Registry _definitions;

			[[nodiscard]] bool _covers(const Bounds &bounds) const
			{
				if (!spk::Geometry::BoundsAlgorithm::finite(bounds.minimum) || !spk::Geometry::BoundsAlgorithm::finite(bounds.maximum))
				{
					return false;
				}
				try
				{
					auto first = ChunkType::worldToChunkCoordinate(bounds.minimum);
					const auto last = ChunkType::worldToChunkCoordinate(bounds.maximum);
					const auto origin = ChunkType::chunkCoordinateToWorld(first);
					constexpr auto minimum = std::numeric_limits<std::int32_t>::min();
					const auto includeLower = [](double value, std::int64_t boundary, std::int32_t &coordinate) {
						if (value == static_cast<double>(boundary))
						{
							if (coordinate == minimum)
							{
								return false;
							}
							--coordinate;
						}
						return true;
					};
					if (!includeLower(bounds.minimum.x, origin.x, first.x) || !includeLower(bounds.minimum.y, origin.y, first.y) || !includeLower(bounds.minimum.z, origin.z, first.z))
					{
						return false;
					}
					const std::array<std::uint64_t, 3> size{
						static_cast<std::uint64_t>(static_cast<std::int64_t>(last.x) - first.x + 1),
						static_cast<std::uint64_t>(static_cast<std::int64_t>(last.y) - first.y + 1),
						static_cast<std::uint64_t>(static_cast<std::int64_t>(last.z) - first.z + 1)};
					std::uint64_t count = 1;
					for (const auto dimension : size)
					{
						if (dimension == 0 || count > _ready.size() / dimension)
						{
							return false;
						}
						count *= dimension;
					}
					for (std::int64_t z = first.z; z <= last.z; ++z)
					{
						for (std::int64_t y = first.y; y <= last.y; ++y)
						{
							for (std::int64_t x = first.x; x <= last.x; ++x)
							{
								if (!_ready.contains({static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), static_cast<std::int32_t>(z)}))
								{
									return false;
								}
							}
						}
					}
					return true;
				} catch (const spk::Exception &)
				{
					return false;
				}
			}

		public:
			explicit Snapshot(std::map<Coordinate, spk::Voxel::Volume> ready, const spk::Voxel::Definition::Registry &definitions) :
				_ready(std::move(ready)),
				_definitions(definitions)
			{
			}

			// A point outside a voxel's convex hull cannot be inside its
			// authored surface. Concave hull interiors remain uncertified.
			bool certifiesExterior(const Vector &point) const override
			{
				try
				{
					const auto coordinate = ChunkType::worldToChunkCoordinate(point);
					const auto found = _ready.find(coordinate);
					if (found == _ready.end())
					{
						return false;
					}
					const auto local = ChunkType::worldToLocalCoordinate(point);
					const spk::Vector3UInt position{static_cast<std::uint32_t>(local.x), static_cast<std::uint32_t>(local.y), static_cast<std::uint32_t>(local.z)};
					const auto cell = _definitions.cellFromPacked(found->second.atRaw(position));
					if (!cell.definition().isBlocking())
					{
						return true;
					}
					const Vector p{local.x - position.x, local.y - position.y, local.z - position.z};
					const auto &triangles = cell.definition().shape().instance({cell.horizontalOrientation(), cell.verticalOrientation()}).triangles();
					for (const auto &face : triangles)
					{
						if (face.vertices.size() < 3)
						{
							continue;
						}
						const Vector a = face.vertices[0].position;
						const Vector b = face.vertices[1].position;
						const Vector c = face.vertices[2].position;
						auto normal = (b - a).cross(c - a);
						const double length = std::hypot(normal.x, normal.y, normal.z);
						if (!std::isfinite(length) || length == 0.0)
						{
							continue;
						}
						normal = normal / Vector{length, length, length};
						const double side = (p - a).dot(normal);
						if (std::abs(side) <= 1e-8)
						{
							continue;
						}
						if (side < 0.0)
						{
							normal = -normal;
						}
						bool supporting = true;
						for (const auto &other : triangles)
						{
							for (const auto &vertex : other.vertices)
							{
								const Vector v = vertex.position;
								if ((v - a).dot(normal) > 0.0)
								{
									supporting = false;
									break;
								}
							}
							if (!supporting)
							{
								break;
							}
						}
						if (supporting)
						{
							return true;
						}
					}
					return false;
				} catch (const spk::Exception &)
				{
					return false;
				}
			}

			bool coversRay(const spk::Geometry::Ray &ray) const override
			{
				const auto bounds = spk::Geometry::BoundsAlgorithm::bounds(ray);
				return bounds && _covers(*bounds);
			}

			bool coversRegion(const spk::CollisionSystem::Region &region) const override
			{
				const auto boundsOf = [](const auto &shape) {
					return spk::Geometry::BoundsAlgorithm::bounds(shape);
				};
				const auto bounds = std::visit(boundsOf, region);
				return bounds && _covers(*bounds);
			}
		};

		struct Tracked
		{
			Entity3D *entity = nullptr;
			spk::MeshCollider *collider = nullptr;
			LifeCycle::DestructionContract destruction;
			BehaviourCollection::OnBehaviourEditionContract behaviourRemoval;
			std::optional<Publication> publication;
		};

		Collection *_collection = nullptr;
		std::optional<spk::Voxel::Mesher::PhysicalPolicy> _policy;
		Products _products = Products::PhysicalOnly;
		typename Collection::EditionContract _edition;
		typename Collection::EditionContract _removal;
		LifeCycle::DestructionContract _collectionDestruction;
		std::map<Coordinate, Tracked> _trackedCollection;
		std::set<Coordinate> _dirtyContainer;
		std::uint64_t _revision = 0;
		inline static std::atomic_uint64_t _nextIdentity{1};
		const std::uint64_t _identity = _nextIdentity.fetch_add(1, std::memory_order_relaxed);
		std::uint64_t _epoch = 0;
		spk::Voxel::Occlusion::Cache _occlusionCache;
		Statistics _lastStatistics;

		[[nodiscard]] bool _canonical(const Coordinate &coordinate, const Entity3D &entity) const
		{
			if (_collection == nullptr || _collection->engine() != engine() || _collection->root().transform().modelMatrix() != Matrix4x4::identity())
			{
				return false;
			}
			const auto origin = ChunkType::chunkCoordinateToWorld(coordinate);
			constexpr std::int64_t exactLimit = std::int64_t{1} << 53;
			if (origin.x < -exactLimit || origin.x > exactLimit || origin.y < -exactLimit || origin.y > exactLimit || origin.z < -exactLimit || origin.z > exactLimit)
			{
				return false;
			}
			const auto &matrix = entity.transform().modelMatrix();
			for (std::size_t column = 0; column < 4; ++column)
			{
				for (std::size_t row = 0; row < 4; ++row)
				{
					if (column == 3 && row < 3)
					{
						continue;
					}
					if (matrix[column][row] != (column == row ? 1.0f : 0.0f))
					{
						return false;
					}
				}
			}
			return static_cast<double>(matrix[3][0]) == static_cast<double>(origin.x) && static_cast<double>(matrix[3][1]) == static_cast<double>(origin.y) && static_cast<double>(matrix[3][2]) == static_cast<double>(origin.z);
		}

		[[nodiscard]] bool _current(const Coordinate &coordinate, const Tracked &tracked) const
		{
			return tracked.entity != nullptr && tracked.collider != nullptr && tracked.destruction.isValid() && tracked.publication.has_value() && tracked.collider->isEffectivelyActive() && tracked.collider->mesh().identifier() == tracked.publication->physical.identifier() && tracked.collider->center() == spk::Vector3{} && tracked.collider->orientation() == Quaternion::identity() && tracked.collider->mode() == spk::Collider::Mode::Solid && _canonical(coordinate, *tracked.entity);
		}

		void _invalidate(const Coordinate &coordinate)
		{
			_dirtyContainer.insert(coordinate);
			auto found = _trackedCollection.find(coordinate);
			if (found == _trackedCollection.end())
			{
				return;
			}
			auto &tracked = found->second;
			tracked.publication.reset();
			if (tracked.collider != nullptr && tracked.destruction.isValid())
			{
				tracked.collider->unbind();
			}
		}

		void _mark(const Coordinate &coordinate)
		{
			++_epoch;
			_invalidate(coordinate);
			constexpr auto min = std::numeric_limits<std::int32_t>::min();
			constexpr auto max = std::numeric_limits<std::int32_t>::max();
			if (coordinate.x > min)
			{
				_invalidate({coordinate.x - 1, coordinate.y, coordinate.z});
			}
			if (coordinate.x < max)
			{
				_invalidate({coordinate.x + 1, coordinate.y, coordinate.z});
			}
			if (coordinate.y > min)
			{
				_invalidate({coordinate.x, coordinate.y - 1, coordinate.z});
			}
			if (coordinate.y < max)
			{
				_invalidate({coordinate.x, coordinate.y + 1, coordinate.z});
			}
			if (coordinate.z > min)
			{
				_invalidate({coordinate.x, coordinate.y, coordinate.z - 1});
			}
			if (coordinate.z < max)
			{
				_invalidate({coordinate.x, coordinate.y, coordinate.z + 1});
			}
		}

		void _abandon()
		{
			++_epoch;
			_edition.resign();
			_removal.resign();
			_collectionDestruction.resign();
			_trackedCollection.clear();
			_dirtyContainer.clear();
			_policy.reset();
			_occlusionCache.clear();
			_collection = nullptr;
		}

		Tracked &_track(const Coordinate &coordinate, Entity3D &entity)
		{
			auto &tracked = _trackedCollection[coordinate];
			if (tracked.entity != &entity || !tracked.destruction.isValid())
			{
				tracked = Tracked{};
				tracked.entity = &entity;
				tracked.destruction = entity.subscribeToDestruction([this, coordinate]() {
					if (auto found = _trackedCollection.find(coordinate); found != _trackedCollection.end())
					{
						found->second.entity = nullptr;
						found->second.collider = nullptr;
						found->second.publication.reset();
						_dirtyContainer.insert(coordinate);
					}
				});
			}
			if (tracked.collider == nullptr)
			{
				tracked.collider = &entity.addBehaviour<spk::MeshCollider>("Voxel physical mesh");
				tracked.behaviourRemoval = entity.subscribeToBehaviourRemoval([this, coordinate](Behaviour &removed) {
					if (auto found = _trackedCollection.find(coordinate); found != _trackedCollection.end() && found->second.collider == &removed)
					{
						found->second.collider = nullptr;
						found->second.publication.reset();
						_dirtyContainer.insert(coordinate);
					}
				});
			}
			return tracked;
		}

	protected:
		void _updateState(UpdateContext &) override
		{
			synchronize();
		}

	public:
		GeometrySystem() :
			spk::CollisionSystem::CoverageSource("Voxel chunk geometry")
		{
		}

		~GeometrySystem() override
		{
			unbind();
		}

		void attach(spk::EngineHeadless *next) override
		{
			if (next != engine())
			{
				unbind();
			}
			spk::CollisionSystem::CoverageSource::attach(next);
		}

		void bind(Collection &collection, const spk::Voxel::Definition::Registry &definitions, Products products = Products::PhysicalOnly)
		{
			if (_collection != nullptr || engine() == nullptr || collection.engine() != engine())
			{
				throw spk::Exception("Voxel geometry requires an unbound system and a collection in the same engine");
			}
			const auto &sources = Registry<spk::CollisionSystem::CoverageSource, spk::EngineHeadless *>::instance().elements(engine());
			for (const auto *source : sources)
			{
				const auto *other = dynamic_cast<const GeometrySystem *>(source);
				if (other != nullptr && other != this && other->collection() == &collection)
				{
					throw spk::Exception("Voxel collection already has a geometry system");
				}
			}
			++_epoch;
			_policy.emplace(definitions);
			_collection = &collection;
			_products = products;
			_edition = collection.subscribeToChunkEdition([this](const Coordinate &coordinate) {
				_mark(coordinate);
			});
			_removal = collection.subscribeToChunkRemoval([this](const Coordinate &coordinate) {
				_trackedCollection.erase(coordinate);
				_mark(coordinate);
			});
			_collectionDestruction = collection.root().subscribeToDestruction([this]() {
				_abandon();
			});
			for (const auto &[coordinate, entry] : collection)
			{
				(void)entry;
				_dirtyContainer.insert(coordinate);
			}
		}

		void unbind()
		{
			_edition.resign();
			_removal.resign();
			_collectionDestruction.resign();
			for (auto &[coordinate, tracked] : _trackedCollection)
			{
				(void)coordinate;
				tracked.behaviourRemoval.resign();
				if (tracked.collider != nullptr && tracked.entity != nullptr && tracked.destruction.isValid())
				{
					tracked.entity->removeBehaviour(*tracked.collider);
				}
			}
			_abandon();
		}

		[[nodiscard]] std::uint64_t identity() const noexcept
		{
			return _identity;
		}

		[[nodiscard]] std::uint64_t epoch() const noexcept
		{
			return _epoch;
		}

		[[nodiscard]] const Collection *collection() const noexcept
		{
			return _collection;
		}

		[[nodiscard]] bool matchesDefinitions(const spk::Voxel::Definition::Registry &definitions) const noexcept
		{
			return _policy && _policy->matches(definitions);
		}

		[[nodiscard]] Products products() const noexcept
		{
			return _products;
		}

		[[nodiscard]] const Statistics &lastStatistics() const noexcept
		{
			return _lastStatistics;
		}

		[[nodiscard]] const Publication *tryGet(const Coordinate &coordinate) const
		{
			const auto found = _trackedCollection.find(coordinate);
			return found != _trackedCollection.end() && _current(coordinate, found->second) ? &*found->second.publication : nullptr;
		}

		void synchronize()
		{
			if (_collection == nullptr)
			{
				return;
			}
			for (auto &[coordinate, tracked] : _trackedCollection)
			{
				if (!_current(coordinate, tracked))
				{
					_invalidate(coordinate);
				}
			}
			Statistics statistics;
			const std::vector<Coordinate> work(_dirtyContainer.begin(), _dirtyContainer.end());
			for (const auto &coordinate : work)
			{
				auto *entry = _collection->tryGetEntry(coordinate);
				if (entry == nullptr)
				{
					_dirtyContainer.erase(coordinate);
					continue;
				}
				if (!_canonical(coordinate, entry->entity()))
				{
					continue;
				}
				auto &tracked = _track(coordinate, entry->entity());
				Mesher mesher(*_collection, coordinate);
				mesher.attachCache(_occlusionCache);
				const auto start = std::chrono::steady_clock::now();
				Publication next;
				if (_products == Products::PhysicalAndVisual)
				{
					auto products = mesher.bakeWithPhysics(entry->chunk().volume(), *_policy);
					next.physical = std::move(products.physical);
					next.visual.emplace(std::move(products.visual));
					if (next.physical.identifier() == next.visual->depthMesh().identifier())
					{
						++statistics.sharedMeshes;
					}
				}
				else
				{
					next.physical = mesher.bakePhysical(entry->chunk().volume(), *_policy);
				}
				statistics.bakeTime += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start);
				++statistics.chunks;
				next.revision = ++_revision;
				++_epoch;
				tracked.collider->setCenter({});
				tracked.collider->setOrientation(Quaternion::identity());
				tracked.collider->setMode(spk::Collider::Mode::Solid);
				tracked.collider->activate();
				tracked.collider->bind(next.physical);
				tracked.publication = std::move(next);
				_dirtyContainer.erase(coordinate);
			}
			_lastStatistics = statistics;
		}

		[[nodiscard]] std::shared_ptr<const spk::CollisionSystem::Coverage> captureCoverage() const override
		{
			if (_collection == nullptr)
			{
				return nullptr;
			}
			std::map<Coordinate, spk::Voxel::Volume> ready;
			for (const auto &[coordinate, tracked] : _trackedCollection)
			{
				if (_current(coordinate, tracked))
				{
					const ChunkType *chunk = nullptr;
					if (_collection->tryGet(coordinate, chunk))
					{
						ready.emplace(coordinate, chunk->volume());
					}
				}
			}
			return std::make_shared<const Snapshot>(std::move(ready), _policy->definitions());
		}
	};
}
