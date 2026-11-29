#pragma once
#include "voxel/prefab.hpp"
#include <functional>
#include <set>

namespace spk::World::Voxel
{
	class PrefabDistribution
	{
	public:
		using Asset = spk::Voxel::Prefab;
		using Orientation = spk::Voxel::Shape::HorizontalOrientation;
		using SurfaceSample = std::function<std::optional<std::int64_t>(Vector2Int offset)>;
		struct Choice
		{
			std::string prefab;
			double weight = 1;
		};
		struct Rule
		{
			std::uint64_t id;
			std::string biome;
			std::vector<Choice> choices;
			Vector2UInt spacing{1, 1};
			Vector2UInt jitter{};
			Vector2Int offset{};
			double probability = 1;
			std::vector<Orientation> rotations{Orientation::XPositive, Orientation::ZNegative, Orientation::XNegative, Orientation::ZPositive};
			Vector2UInt consultation{};
			std::function<double(const ChunkWorldCoordinate &, const SurfaceSample &)> suitability;
		};
		struct Region
		{
			Vector2Int minimum, maximum;
		};
		using ColumnContainer = std::vector<Vector2Int>;
		struct Candidate
		{
			ChunkWorldCoordinate position;
			const Choice &choice;
			Orientation rotation;
			double draw;
		};

	private:
		std::uint64_t _seed;
		std::vector<Rule> _rules;
		Region _region;
		void _collect(std::set<Vector2Int> &output, std::int64_t x0, std::int64_t z0, std::int64_t x1, std::int64_t z1) const;

	public:
		PrefabDistribution(std::uint64_t seed = 0, std::vector<Rule> rules = {}, std::optional<Region> sourceRegion = {});
		[[nodiscard]] const auto &rules() const noexcept
		{
			return _rules;
		}
		[[nodiscard]] bool contains(Vector2Int column) const noexcept;
		[[nodiscard]] ColumnContainer sources(Vector2Int target, Vector2Int size, const Asset::Registry &assets) const;
		[[nodiscard]] ColumnContainer terrain(std::span<const Vector2Int> sources, Vector2Int size) const;
		void visit(std::size_t ruleIndex, Vector2Int source, Vector2Int size, const std::function<void(const Candidate &)> &visitor) const;
		template <typename TChunk, typename TData>
		class DistributionPass;
		template <typename TChunk, typename TData>
		class NeighborhoodPass;
		template <typename TChunk, typename TData>
		class ApplicationPass;
	};
}
