#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <utility>

#include "design_pattern/life_cycle.hpp"
#include "engine/entity3d.hpp"
#include "exception.hpp"
#include "rendering/engine/engine.hpp"
#include "shadow_map/contributor.hpp"
#include "voxel/palette.hpp"
#include "voxel/renderer.hpp"
#include "voxel/rendering_system.hpp"
#include "world/chunk_collection.hpp"
#include "world/voxel/chunk_geometry_system.hpp"
#include "world/voxel/chunk_mesher.hpp"

namespace spk::World::Voxel
{
	template <std::int32_t SX, std::int32_t SY, std::int32_t SZ>
	class Chunk<SX, SY, SZ>::RenderingSystem : public spk::Voxel::RenderingSystem
	{
	public:
		using ChunkType = Chunk<SX, SY, SZ>;
		using Collection = World::ChunkCollection<ChunkType>;
		using Coordinate = World::ChunkCoordinate;

		struct Statistics
		{
			std::size_t chunks = 0;
			std::size_t voxels = 0;
			std::size_t opaqueVertices = 0;
			std::size_t translucentVertices = 0;
			std::size_t opaqueTriangles = 0;
			std::size_t translucentTriangles = 0;
			std::chrono::nanoseconds meshingTime{0};

			[[nodiscard]] double nanosecondsPerVoxel() const noexcept
			{
				return voxels == 0 ? 0.0 : static_cast<double>(meshingTime.count()) / voxels;
			}

			[[nodiscard]] double millisecondsPerChunk() const noexcept
			{
				return chunks == 0 ? 0.0 : static_cast<double>(meshingTime.count()) / (1000000.0 * chunks);
			}
		};

	private:
		struct Tracked
		{
			Entity3D *entity;
			LifeCycle::DestructionContract destruction;
			bool ownsRenderer;
			bool ownsShadowContributor;
		};

		Collection *_collection = nullptr;
		std::optional<spk::Palette> _palette;
		std::optional<spk::Voxel::Definition::Registry> _definitions;
		typename Collection::EditionContract _edition;
		LifeCycle::DestructionContract _collectionDestruction;
		std::map<Coordinate, Tracked> _tracked;
		std::set<Coordinate> _dirty;
		Statistics _lastStatistics;
		spk::Voxel::Occlusion::Cache _occlusionCache;

		void _mark(const Coordinate &coordinate)
		{
			_dirty.insert(coordinate);
			constexpr auto Min = std::numeric_limits<std::int32_t>::min();
			constexpr auto Max = std::numeric_limits<std::int32_t>::max();
			if (coordinate.x > Min)
			{
				_dirty.insert({coordinate.x - 1, coordinate.y, coordinate.z});
			}
			if (coordinate.x < Max)
			{
				_dirty.insert({coordinate.x + 1, coordinate.y, coordinate.z});
			}
			if (coordinate.y > Min)
			{
				_dirty.insert({coordinate.x, coordinate.y - 1, coordinate.z});
			}
			if (coordinate.y < Max)
			{
				_dirty.insert({coordinate.x, coordinate.y + 1, coordinate.z});
			}
			if (coordinate.z > Min)
			{
				_dirty.insert({coordinate.x, coordinate.y, coordinate.z - 1});
			}
			if (coordinate.z < Max)
			{
				_dirty.insert({coordinate.x, coordinate.y, coordinate.z + 1});
			}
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
				const bool ownsRenderer = entry.entity().getComponent<spk::Voxel::Renderer>() == nullptr;
				const bool ownsShadowContributor = entry.entity().getComponent<spk::ShadowMap::Contributor>() == nullptr;
				auto destruction = entry.entity().subscribeToDestruction([this, coordinate]() {
					_mark(coordinate);
				});
				_tracked.emplace(coordinate, Tracked{&entry.entity(), std::move(destruction), ownsRenderer, ownsShadowContributor});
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
		RenderingSystem() = default;

		~RenderingSystem() override
		{
			unbind();
		}

		RenderingSystem(const RenderingSystem &) = delete;
		RenderingSystem &operator=(const RenderingSystem &) = delete;

		void bind(Collection &collection, spk::Palette palette, const spk::Voxel::Definition::Registry &definitions)
		{
			if (_collection != nullptr)
			{
				throw spk::Exception("Voxel chunk rendering system is already bound");
			}
			if (dynamic_cast<spk::Engine *>(engine()) == nullptr || collection.engine() != engine())
			{
				throw spk::Exception("Voxel chunk rendering requires a collection attached to the same Graphics Engine");
			}
			_collection = &collection;
			_definitions = definitions;
			_palette.emplace(std::move(palette));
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
				if (tracked.ownsShadowContributor && tracked.destruction.isValid())
				{
					if (auto *caster = tracked.entity->getComponent<spk::ShadowMap::Contributor>(); caster != nullptr)
					{
						tracked.entity->removeComponent(*caster);
					}
				}
				if (tracked.ownsRenderer && tracked.destruction.isValid())
				{
					if (spk::Voxel::Renderer *renderer = tracked.entity->getComponent<spk::Voxel::Renderer>(); renderer != nullptr)
					{
						tracked.entity->removeComponent(*renderer);
					}
				}
			}
			_tracked.clear();
			_dirty.clear();
			_palette.reset();
			_definitions.reset();
			_occlusionCache.clear();
			_collection = nullptr;
		}

		void attach(spk::EngineHeadless *next) override
		{
			if (next != engine())
			{
				unbind();
			}
			spk::Voxel::RenderingSystem::attach(next);
		}

		void synchronize()
		{
			if (_collection == nullptr || _dirty.empty())
			{
				return;
			}
			if (_collection->engine() != engine())
			{
				throw spk::Exception("Voxel chunk rendering collection is no longer attached to this Engine");
			}
			_track();
			typename ChunkType::GeometrySystem *publicationSystem = nullptr;
			const auto &sources = Registry<spk::CollisionSystem::CoverageSource, spk::EngineHeadless *>::instance().elements(engine());
			for (auto *source : sources)
			{
				auto *candidate = dynamic_cast<typename ChunkType::GeometrySystem *>(source);
				if (candidate != nullptr && candidate->collection() == _collection && candidate->matchesDefinitions(*_definitions) && candidate->products() == ChunkType::GeometrySystem::Products::PhysicalAndVisual)
				{
					publicationSystem = candidate;
					break;
				}
			}
			if (publicationSystem != nullptr)
			{
				publicationSystem->synchronize();
			}
			Statistics next;
			const auto work = std::exchange(_dirty, {});
			for (const Coordinate &coordinate : work)
			{
				auto found = _tracked.find(coordinate);
				if (found == _tracked.end())
				{
					continue;
				}

				ChunkType &chunk = _collection->at(coordinate);
				Mesher mesher(*_collection, coordinate);
				mesher.attachCache(_occlusionCache);
				const auto start = std::chrono::steady_clock::now();
				const auto *published = publicationSystem == nullptr ? nullptr : publicationSystem->tryGet(coordinate);
				spk::Voxel::Geometry geometry = published != nullptr && published->visual ? *published->visual : mesher.bake(chunk.volume(), *_definitions);
				next.meshingTime += std::chrono::duration_cast<std::chrono::nanoseconds>(
					std::chrono::steady_clock::now() - start);
				++next.chunks;
				next.voxels += static_cast<std::size_t>(SX) * SY * SZ;
				next.opaqueVertices += geometry.opaqueMesh().vertexCount();
				next.translucentVertices += geometry.transparentMesh().vertexCount();
				next.opaqueTriangles += geometry.opaqueMesh().indexCount() / 3;
				next.translucentTriangles += geometry.transparentMesh().indexCount() / 3;

				Entity3D &entity = *found->second.entity;
				spk::Voxel::Renderer *renderer = entity.getComponent<spk::Voxel::Renderer>();
				if (renderer == nullptr)
				{
					renderer = &entity.addComponent<spk::Voxel::Renderer>();
				}
				renderer->bind(*_palette);
				renderer->bind(std::move(geometry));

				auto *caster = entity.getComponent<spk::ShadowMap::Contributor>();
				if (caster == nullptr)
				{
					caster = &entity.addComponent<spk::ShadowMap::Contributor>();
					caster->setShadowMode(spk::ShadowMap::Mode::Static);
					found->second.ownsShadowContributor = true;
				}
				// A caller-supplied contributor remains an explicit shadow override.
				if (found->second.ownsShadowContributor)
				{
					caster->bind(renderer->geometry()->depthMesh());
				}
			}
			_lastStatistics = next;
		}

		[[nodiscard]] const Statistics &lastStatistics() const noexcept
		{
			return _lastStatistics;
		}

		void prepareViewRenderSnapshot(const spk::EngineView::CaptureContext &) override
		{
			synchronize();
		}

		void buildViewRenderSnapshot(
			spk::RenderSnapshot::Builder &builder,
			const spk::EngineView::CaptureContext &context) override
		{
			synchronize();
			spk::Voxel::RenderingSystem::buildViewRenderSnapshot(builder, context);
		}
	};
}
