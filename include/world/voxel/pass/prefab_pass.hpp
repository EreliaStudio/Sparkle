#pragma once

#include "diagnostics/profiler.hpp"
#include "world/generator.hpp"
#include "world/voxel/prefab_distribution.hpp"
#include <cmath>

namespace spk::World::Voxel
{
	template <typename TChunk, typename TData>
	class PrefabDistribution::DistributionPass : public World::Generator<TChunk, TData>::ColumnPass
	{
		using Context = typename World::Generator<TChunk, TData>::Context;
		static constexpr Vector2Int Footprint{TChunk::Size.x, TChunk::Size.z};
		struct Surface
		{
			const typename TData::Column &column;
			Vector2UInt local;
			std::optional<std::int64_t> height() const
			{
				return column.strata->at(local)->firstEmptyAbove();
			}
		};

		static std::optional<Surface> _surface(const TData &data, ChunkWorldCoordinate p)
		{
			p.y = 0;
			if (p.x < std::int64_t(INT32_MIN) * Footprint.x || p.x >= (std::int64_t(INT32_MAX) + 1) * Footprint.x ||
				p.z < std::int64_t(INT32_MIN) * Footprint.y || p.z >= (std::int64_t(INT32_MAX) + 1) * Footprint.y)
			{
				return {};
			}
			const auto c = TChunk::worldToChunkCoordinate(p);
			const Vector2Int column{c.x, c.z};
			if (!data.world().distribution.contains(column))
			{
				return {};
			}
			const auto local = TChunk::worldToLocalCoordinate(p);
			return Surface{data.column(column), {static_cast<unsigned>(local.x), static_cast<unsigned>(local.z)}};
		}

		static void _place(typename TData::Column::PlacementContainer &output, const TData &data, const Rule &rule, const World::Biome &biome, const Candidate &candidate)
		{
			const auto surface = _surface(data, candidate.position);
			if (!surface)
			{
				return;
			}
			const auto height = surface->height();
			if (!height)
			{
				return;
			}
			auto position = candidate.position;
			position.y = *height;
			const auto influences = surface->column.influences->interpolate(Vector2(surface->local));
			double probability = 0;
			for (const auto &influence : influences)
			{
				if (influence.biome == &biome)
				{
					probability += influence.weight * rule.probability;
				}
			}
			if (candidate.draw >= probability)
			{
				return;
			}
			if (rule.suitability)
			{
				const double factor = rule.suitability(position, [&](Vector2Int offset) -> std::optional<std::int64_t> {
					if (std::abs(std::int64_t(offset.x)) > rule.consultation.x || std::abs(std::int64_t(offset.y)) > rule.consultation.y)
					{
						throw Exception("Prefab suitability requested terrain outside its consultation bounds");
					}
					auto sample = _surface(data, {position.x + offset.x, 0, position.z + offset.y});
					return sample ? sample->height() : std::nullopt;
				});
				if (!std::isfinite(factor) || factor < 0 || factor > 1)
				{
					throw Exception("Invalid prefab suitability probability");
				}
				if (candidate.draw >= probability * factor)
				{
					return;
				}
			}
			output.push_back({candidate.choice.prefab, position, candidate.rotation});
		}

	public:
		std::uint64_t mask() const override
		{
			return 16;
		}
		std::uint64_t dependencyMask() const override
		{
			return 5;
		}

	protected:
		spk::Task<void>::Routine _applyColumn(const Vector2Int &source, Context &context) override
		{
			auto &data = context.data();
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			spk::Profiler::TimeMeasurement::Scope scope(data.profiler().timeMeasurement("Prefab distribution"));
#endif
			const auto &world = data.world();
			typename TData::Column::PlacementContainer placements;
			const auto &distribution = world.distribution;
			if (distribution.contains(source))
			{
				const auto terrain = distribution.terrain(std::span(&source, 1), Footprint);
				auto dependencies = context.request(terrain, 5);
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
				scope.pause();
#endif
				(void)co_await dependencies;
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
				scope.resume();
#endif
				for (std::size_t i = 0; i < distribution.rules().size(); ++i)
				{
					const auto &entry = distribution.rules()[i];
					distribution.visit(i, source, Footprint, [&](const Candidate &candidate) {
						_place(placements, data, *entry.rule, *entry.biome, candidate);
					});
				}
			}
			data.column(source).placements = std::move(placements);
			co_return;
		}
	};

	template <typename TChunk, typename TData>
	class PrefabDistribution::NeighborhoodPass : public World::Generator<TChunk, TData>::ColumnPass
	{
		using Context = typename World::Generator<TChunk, TData>::Context;

	public:
		std::uint64_t mask() const override
		{
			return 32;
		}
		std::uint64_t dependencyMask() const override
		{
			return 16 | 5;
		}

	protected:
		spk::Task<void>::Routine _applyColumn(const Vector2Int &target, Context &context) override
		{
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			spk::Profiler::TimeMeasurement::Scope scope(context.data().profiler().timeMeasurement("Prefab neighborhood"));
#endif
			const Vector2Int size{TChunk::Size.x, TChunk::Size.z};
			const auto &world = context.data().world();
			auto sources = world.distribution.sources(target, size);
			const auto terrain = world.distribution.terrain(sources, size);
			auto terrainDependencies = context.request(terrain, 5);
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			scope.pause();
#endif
			(void)co_await terrainDependencies;
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			scope.resume();
#endif
			auto sourceDependencies = context.request(sources, 16);
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			scope.pause();
#endif
			(void)co_await sourceDependencies;
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			scope.resume();
#endif
			context.data().column(target).prefabSources = std::move(sources);
			co_return;
		}
	};

	template <typename TChunk, typename TData>
	class PrefabDistribution::ApplicationPass : public World::Generator<TChunk, TData>::Pass
	{
		using Context = typename World::Generator<TChunk, TData>::Context;

	public:
		std::uint64_t mask() const override
		{
			return 64;
		}
		std::uint64_t dependencyMask() const override
		{
			return 32 | 8;
		}
		spk::Task<void>::Routine apply(const ChunkCoordinate &coordinate, Context &context) override
		{
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
			spk::Profiler::TimeMeasurement::Scope scope(context.data().profiler().timeMeasurement("Prefab application"));
#endif
			auto &builder = context.data().chunk(coordinate).builder;
			const auto &data = std::as_const(context.data());
			const auto origin = TChunk::chunkCoordinateToWorld(coordinate);
			for (auto source : data.column(coordinate).prefabSources)
			{
				for (const auto &placement : data.column(source).placements)
				{
					placement.apply(builder, origin);
				}
			}
			co_return;
		}
	};
}
