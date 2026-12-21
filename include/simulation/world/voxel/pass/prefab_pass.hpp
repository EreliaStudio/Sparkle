#pragma once

#include "diagnostics/profiler.hpp"
#include "simulation/world/generator.hpp"
#include "simulation/world/voxel/pass/strata_generation_pass.hpp"
#include "simulation/world/voxel/prefab_distribution.hpp"
#include <cmath>

namespace spk::World::Voxel
{
	template <typename TChunk, typename TData>
	class PrefabDistribution::DistributionPass : public World::Generator<TChunk, TData>::ColumnPass
	{
		using Context = typename World::Generator<TChunk, TData>::Context;
		static constexpr Vector2Int Footprint{TChunk::Size.x, TChunk::Size.z};
		using StrataPass = Strata::GenerationPass<TChunk, TData, TData::InfluenceCapacity>;
		struct Surface
		{
			Vector2Int column;
			Vector2UInt local;
		};
		struct Pending
		{
			const BoundRule &entry;
			Candidate candidate;
			Surface surface;
			double probability = 0.0;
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
			return Surface{column, {static_cast<unsigned>(local.x), static_cast<unsigned>(local.z)}};
		}

		static double _probability(const TData &data, const Pending &pending)
		{
			const auto &grid = *data.column(pending.surface.column).influences;
			const auto position = Vector2(pending.surface.local);
			const auto probability = [&](const auto &cell) {
				double result = 0;
				for (const auto &influence : cell)
				{
					if (influence.biome == pending.entry.biome && influence.weight > 0.0f)
					{
						result += influence.weight * pending.entry.rule->probability;
					}
				}
				return result;
			};
			if (const auto *cell = grid.alignedSample(position))
			{
				return probability(*cell);
			}
			return probability(grid.interpolate(position));
		}

		static void _collectTerrain(std::set<Vector2Int> &columns, const PrefabDistribution &distribution, const Pending &pending)
		{
			const auto &rule = *pending.entry.rule;
			const auto &position = pending.candidate.position;
			const auto divide = [](std::int64_t value, std::int64_t extent) {
				return value / extent - (value % extent < 0);
			};
			const std::int64_t rx = rule.suitability ? rule.consultation.x : 0;
			const std::int64_t rz = rule.suitability ? rule.consultation.y : 0;
			const auto x0 = std::max<std::int64_t>(INT32_MIN, divide(position.x - rx, Footprint.x));
			const auto x1 = std::min<std::int64_t>(INT32_MAX, divide(position.x + rx, Footprint.x));
			const auto z0 = std::max<std::int64_t>(INT32_MIN, divide(position.z - rz, Footprint.y));
			const auto z1 = std::min<std::int64_t>(INT32_MAX, divide(position.z + rz, Footprint.y));
			for (auto x = x0; x <= x1; ++x)
			{
				for (auto z = z0; z <= z1; ++z)
				{
					const Vector2Int column{static_cast<int>(x), static_cast<int>(z)};
					if (distribution.contains(column))
					{
						columns.insert(column);
					}
				}
			}
		}

		static void _place(typename TData::Column::PlacementContainer &output, const TData &data, StrataPass &strata, const Pending &pending)
		{
			const auto &rule = *pending.entry.rule;
			const auto &candidate = pending.candidate;
			const auto height = strata.surfaceAt(pending.surface.column, data, pending.surface.local);
			if (!height)
			{
				return;
			}
			auto position = candidate.position;
			position.y = *height;
			if (rule.suitability)
			{
				const double factor = rule.suitability(position, [&](Vector2Int offset) -> std::optional<std::int64_t> {
					if (std::abs(std::int64_t(offset.x)) > rule.consultation.x || std::abs(std::int64_t(offset.y)) > rule.consultation.y)
					{
						throw Exception("Prefab suitability requested terrain outside its consultation bounds");
					}
					const auto sample = _surface(data, {position.x + offset.x, 0, position.z + offset.y});
					return sample ? strata.surfaceAt(sample->column, data, sample->local) : std::nullopt;
				});
				if (!std::isfinite(factor) || factor < 0 || factor > 1)
				{
					throw Exception("Invalid prefab suitability probability");
				}
				if (candidate.draw >= pending.probability * factor)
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
			return 3;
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
				std::vector<Pending> candidates;
				std::set<Vector2Int> anchorCollection;
				for (std::size_t i = 0; i < distribution.rules().size(); ++i)
				{
					const auto &entry = distribution.rules()[i];
					distribution.visit(i, source, Footprint, [&](const Candidate &candidate) {
						if (candidate.draw >= entry.rule->probability)
						{
							return;
						}
						if (const auto surface = _surface(data, candidate.position))
						{
							candidates.push_back({entry, candidate, *surface});
							anchorCollection.insert(surface->column);
						}
					});
				}
				if (!candidates.empty())
				{
					const ColumnContainer anchors(anchorCollection.begin(), anchorCollection.end());
					auto biomeDependencies = context.request(anchors, 1);
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
					scope.pause();
#endif
					(void)co_await biomeDependencies;
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
					scope.resume();
#endif
					std::set<Vector2Int> terrainCollection;
					for (auto &candidate : candidates)
					{
						candidate.probability = _probability(std::as_const(data), candidate);
						if (candidate.candidate.draw < candidate.probability)
						{
							_collectTerrain(terrainCollection, distribution, candidate);
						}
					}
					if (!terrainCollection.empty())
					{
						const ColumnContainer terrain(terrainCollection.begin(), terrainCollection.end());
						auto dependencies = context.request(terrain, 2);
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
						scope.pause();
#endif
						(void)co_await dependencies;
#ifdef SPARKLE_ENABLE_GENERATION_PROFILING
						scope.resume();
#endif
						auto *strata = context.template findPass<StrataPass>(4);
						if (strata == nullptr)
						{
							throw Exception("Prefab distribution requires a voxel strata generation pass");
						}
						for (const auto &candidate : candidates)
						{
							if (candidate.candidate.draw < candidate.probability)
							{
								_place(placements, std::as_const(data), *strata, candidate);
							}
						}
					}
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
			return 16;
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
