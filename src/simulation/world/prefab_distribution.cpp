#include "simulation/world/voxel/prefab_distribution.hpp"
#include "simulation/world/voxel/biome.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
	using Wide = std::int64_t;
	Wide floorDiv(Wide value, Wide extent)
	{
		return value / extent - (value % extent < 0);
	}
	std::uint64_t mix(std::uint64_t v)
	{
		v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9ULL;
		v = (v ^ (v >> 27)) * 0x94d049bb133111ebULL;
		return v ^ (v >> 31);
	}
	double fraction(std::uint64_t value)
	{
		return static_cast<double>(value >> 11) * 0x1p-53;
	}
	void checkSize(spk::Vector2Int size)
	{
		if (size.x <= 0 || size.y <= 0)
		{
			throw spk::Exception("Prefab chunk footprint must be positive");
		}
	}
	using Rule = spk::World::Voxel::PrefabDistribution::Rule;
	void validate(const Rule &rule)
	{
		if (rule.choices.empty() || rule.rotations.empty() || !rule.spacing.x || !rule.spacing.y ||
			!std::isfinite(rule.probability) || rule.probability < 0 || rule.probability > 1)
		{
			throw spk::Exception("Invalid prefab distribution settings");
		}
		double total = 0;
		for (const auto &choice : rule.choices)
		{
			if (!std::isfinite(choice.weight) || choice.weight <= 0)
			{
				throw spk::Exception("Invalid weighted prefab choice");
			}
			total += choice.weight;
		}
		if (!std::isfinite(total))
		{
			throw spk::Exception("Prefab weight sum overflow");
		}
		for (auto angle : rule.rotations)
		{
			(void)spk::Voxel::PackedCell::encode(0, angle, spk::Voxel::Shape::VerticalOrientation::YPositive);
		}
	}
}

namespace spk::World::Voxel
{
	PrefabDistribution::PrefabDistribution(std::uint64_t seed, std::optional<Region> region) :
		_seed(seed),
		_region(region.value_or(Region{{INT32_MIN, INT32_MIN}, {INT32_MAX, INT32_MAX}}))
	{
		if (_region.minimum.x > _region.maximum.x || _region.minimum.y > _region.maximum.y)
		{
			throw Exception("Empty prefab source region");
		}
	}

	void PrefabDistribution::bind(const World::Biome::Registry *registry)
	{
		std::vector<BoundRule> rules;
		std::set<std::uint64_t> ids;
		if (registry)
		{
			registry->forEach([&](const auto &, const World::Biome &base) {
				if (const auto *biome = dynamic_cast<const Biome *>(&base))
				{
					for (const auto &rule : biome->prefabRules())
					{
						validate(rule);
						if (!ids.insert(rule.id).second)
						{
							throw Exception("Duplicate prefab rule identity");
						}
						rules.push_back({biome, &rule});
					}
				}
			});
		}
		std::ranges::sort(rules, {}, [](const BoundRule &entry) {
			return entry.rule->id;
		});
		_rules = std::move(rules);
	}

	bool PrefabDistribution::contains(Vector2Int c) const noexcept
	{
		return c.x >= _region.minimum.x && c.y >= _region.minimum.y && c.x <= _region.maximum.x && c.y <= _region.maximum.y;
	}
	void PrefabDistribution::_collect(std::set<Vector2Int> &out, Wide x0, Wide z0, Wide x1, Wide z1) const
	{
		for (Wide x = std::max<Wide>(x0, _region.minimum.x); x <= std::min<Wide>(x1, _region.maximum.x); ++x)
		{
			for (Wide z = std::max<Wide>(z0, _region.minimum.y); z <= std::min<Wide>(z1, _region.maximum.y); ++z)
			{
				out.emplace(static_cast<int>(x), static_cast<int>(z));
			}
		}
	}
	PrefabDistribution::ColumnContainer PrefabDistribution::sources(Vector2Int target, Vector2Int size) const
	{
		checkSize(size);
		std::set<Vector2Int> result;
		for (const auto &entry : _rules)
		{
			const auto &rule = *entry.rule;
			for (const auto &choice : rule.choices)
			{
				for (auto rotation : rule.rotations)
				{
					const auto box = choice.prefab.bounds(rotation);
					const Wide dx = rule.offset.x, dz = rule.offset.y;
					const Wide x0 = target.x - floorDiv(box.maximum.x + dx + rule.jitter.x + size.x - 1, size.x);
					const Wide z0 = target.y - floorDiv(box.maximum.z + dz + rule.jitter.y + size.y - 1, size.y);
					const Wide x1 = target.x - floorDiv(box.minimum.x + dx - rule.jitter.x, size.x);
					const Wide z1 = target.y - floorDiv(box.minimum.z + dz - rule.jitter.y, size.y);
					_collect(result, x0, z0, x1, z1);
				}
			}
		}
		return {result.begin(), result.end()};
	}
	PrefabDistribution::ColumnContainer PrefabDistribution::terrain(std::span<const Vector2Int> sources, Vector2Int size) const
	{
		checkSize(size);
		std::set<Vector2Int> result;
		for (auto source : sources)
		{
			for (const auto &entry : _rules)
			{
				const auto &rule = *entry.rule;
				const Wide dx = rule.offset.x, dz = rule.offset.y;
				const Wide rx = Wide(rule.jitter.x) + rule.consultation.x, rz = Wide(rule.jitter.y) + rule.consultation.y;
				_collect(result, source.x + floorDiv(dx - rx, size.x), source.y + floorDiv(dz - rz, size.y), source.x + floorDiv(dx + rx + size.x - 1, size.x), source.y + floorDiv(dz + rz + size.y - 1, size.y));
			}
		}
		return {result.begin(), result.end()};
	}
	void PrefabDistribution::visit(std::size_t ruleIndex, Vector2Int source, Vector2Int size, const std::function<void(const Candidate &)> &visitor) const
	{
		checkSize(size);
		if (ruleIndex >= _rules.size())
		{
			throw Exception("Invalid prefab rule index");
		}
		const Rule &rule = *_rules[ruleIndex].rule;
		if (!contains(source) || rule.probability == 0)
		{
			return;
		}
		const Wide ox = Wide(source.x) * size.x, oz = Wide(source.y) * size.y;
		const Wide firstX = -floorDiv(-ox, rule.spacing.x) * rule.spacing.x, firstZ = -floorDiv(-oz, rule.spacing.y) * rule.spacing.y;
		double total = 0;
		for (const auto &choice : rule.choices)
		{
			total += choice.weight;
		}
		for (Wide x = firstX; x < ox + size.x; x += rule.spacing.x)
		{
			for (Wide z = firstZ; z < oz + size.y; z += rule.spacing.y)
			{
				const auto key = mix(mix(_seed) ^ mix(rule.id + 0x243f6a8885a308d3ULL) ^ mix(std::uint64_t(x)) ^ mix(std::uint64_t(z) + 0xd1b54a32d192ed03ULL));
				auto draw = [&](unsigned index) {
					return mix(key + 0x9e3779b97f4a7c15ULL * (index + 1));
				};
				auto jitter = [&](unsigned i, unsigned radius) {
					return Wide(draw(i) % (2ULL * radius + 1)) - radius;
				};
				double pick = fraction(draw(2)) * total;
				const Choice *selected = &rule.choices.back();
				for (const auto &choice : rule.choices)
				{
					if (pick < choice.weight)
					{
						selected = &choice;
						break;
					}
					pick -= choice.weight;
				}
				visitor({{x + rule.offset.x + jitter(0, rule.jitter.x), 0, z + rule.offset.y + jitter(1, rule.jitter.y)}, *selected, rule.rotations[draw(3) % rule.rotations.size()], fraction(draw(4))});
			}
		}
	}
}
