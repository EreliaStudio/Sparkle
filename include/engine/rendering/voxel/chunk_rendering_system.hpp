#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

#include "core/base/exception.hpp"
#include "core/base/life_cycle.hpp"
#include "engine/engine_runtime/engine.hpp"
#include "engine/shadow/contributor.hpp"
#include "engine/rendering/voxel/palette.hpp"
#include "engine/rendering/voxel/renderer.hpp"
#include "engine/rendering/voxel/rendering_system.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/world/chunk_collection.hpp"
#include "engine/world/voxel/chunk_geometry_cache.hpp"
#include "engine/world/voxel/chunk_mesher.hpp"

namespace spk::World::Voxel
{
	template <std::int32_t SX, std::int32_t SY, std::int32_t SZ>
	class Chunk<SX, SY, SZ>::RenderingSystem : public spk::Voxel::RenderingSystem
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
		std::shared_ptr<GeometryCache> _geometryCache;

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
				const bool ownsRenderer = entry.entity().template getComponent<spk::Voxel::Renderer>() == nullptr;
				const bool ownsShadowContributor = entry.entity().template getComponent<spk::ShadowMap::Contributor>() == nullptr;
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

		// When a geometry cache is supplied, dirty chunks are baked once by the
		// cache and shared with other consumers such as chunk collision. The
		// cache must be bound to the same collection and outlive this binding
		// through shared ownership.
		void bind(
			Collection &collection,
			spk::Palette palette,
			const spk::Voxel::Definition::Registry &definitions,
			std::shared_ptr<GeometryCache> geometryCache = {})
		{
			if (_collection != nullptr)
			{
				throw spk::Exception("Voxel chunk rendering system is already bound");
			}
			if (dynamic_cast<spk::Engine *>(engine()) == nullptr || collection.engine() != engine())
			{
				throw spk::Exception("Voxel chunk rendering requires a collection attached to the same Graphics Engine");
			}
			if (geometryCache && (!geometryCache->isBound() || geometryCache->collection() != &collection))
			{
				throw spk::Exception("Voxel chunk rendering geometry cache must be bound to the same collection");
			}
			_collection = &collection;
			_definitions = definitions;
			_palette.emplace(std::move(palette));
			_geometryCache = std::move(geometryCache);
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
					if (auto *caster = tracked.entity->template getComponent<spk::ShadowMap::Contributor>(); caster != nullptr)
					{
						tracked.entity->removeComponent(*caster);
					}
				}
				if (tracked.ownsRenderer && tracked.destruction.isValid())
				{
					if (spk::Voxel::Renderer *renderer = tracked.entity->template getComponent<spk::Voxel::Renderer>(); renderer != nullptr)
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
			_geometryCache.reset();
			_collection = nullptr;
		}

		void attach(spk::Simulation *next) override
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
			Statistics next;
			const auto work = std::exchange(_dirty, {});
			if (_geometryCache != nullptr)
			{
				const auto start = std::chrono::steady_clock::now();
				_geometryCache->synchronize();
				next.meshingTime += std::chrono::duration_cast<std::chrono::nanoseconds>(
					std::chrono::steady_clock::now() - start);
			}
			for (const Coordinate &coordinate : work)
			{
				auto found = _tracked.find(coordinate);
				if (found == _tracked.end())
				{
					continue;
				}

				std::optional<spk::Voxel::Geometry> baked;
				if (_geometryCache != nullptr)
				{
					if (const spk::Voxel::Geometry *cached = _geometryCache->find(coordinate); cached != nullptr)
					{
						baked.emplace(*cached);
					}
				}
				else
				{
					ChunkType &chunk = _collection->at(coordinate);
					Mesher mesher(*_collection, coordinate);
					mesher.attachCache(_occlusionCache);
					const auto start = std::chrono::steady_clock::now();
					baked.emplace(mesher.bake(chunk.volume(), *_definitions));
					next.meshingTime += std::chrono::duration_cast<std::chrono::nanoseconds>(
						std::chrono::steady_clock::now() - start);
				}
				if (!baked)
				{
					continue;
				}
				const spk::Voxel::Geometry &geometry = *baked;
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
				renderer->bind(std::move(*baked));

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
