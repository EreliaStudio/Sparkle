#include "simulation/world/voxel/biome.hpp"
#include "simulation/world/voxel/prefab_distribution.hpp"
#include <algorithm>
#include <gtest/gtest.h>

namespace
{
	using Distribution = spk::World::Voxel::PrefabDistribution;
	using Asset = Distribution::Asset;
	class TestBiome : public spk::World::Voxel::Biome
	{
	public:
		explicit TestBiome(PrefabRuleContainer rules)
		{
			prefabRules() = std::move(rules);
		}

		float groundHeight(const spk::Vector2 &) const override
		{
			return 0;
		}
	};

	Asset asset(unsigned id)
	{
		spk::Voxel::Volume::Builder volume({1, 1, 1});
		volume.set({}, id);
		return Asset::Builder(volume.build()).build();
	}

	Distribution::Rule rule()
	{
		return {.id = 42, .choices = {{asset(1), 1}, {asset(2), 3}}, .spacing = {3, 5}, .jitter = {2, 1}, .offset = {-3, 8}};
	}
	TEST(PrefabDistributionTest, RejectsInvalidRulesAndRegions)
	{
		auto bind = [](TestBiome::PrefabRuleContainer rules) {
			spk::World::Biome::Registry registry;
			registry.add<TestBiome>("woods", std::move(rules));
			Distribution distribution(1);
			distribution.bind(&registry);
		};
		auto r = rule();
		EXPECT_THROW(bind({r, r}), spk::Exception);
		r.spacing.x = 0;
		EXPECT_THROW(bind({r}), spk::Exception);
		r = rule();
		r.probability = NAN;
		EXPECT_THROW(bind({r}), spk::Exception);
		r = rule();
		r.choices[0].weight = -1;
		EXPECT_THROW(bind({r}), spk::Exception);
		r = rule();
		r.rotations = {static_cast<Distribution::Orientation>(45)};
		EXPECT_THROW(bind({r}), spk::Exception);
		EXPECT_THROW((void)Distribution(1, Distribution::Region{{2, 0}, {1, 0}}), spk::Exception);
	}
	TEST(PrefabDistributionTest, BiomeOwnsRulesAndRebindingClearsPreviousRules)
	{
		spk::World::Biome::Registry first;
		const auto *biome = first.add<TestBiome>("woods", TestBiome::PrefabRuleContainer{rule()});
		Distribution d;
		d.bind(&first);
		ASSERT_EQ(d.rules().size(), 1u);
		EXPECT_EQ(d.rules().front().biome, biome);
		EXPECT_EQ(d.rules().front().rule, &static_cast<const TestBiome *>(biome)->prefabRules().front());
		spk::World::Biome::Registry empty;
		d.bind(&empty);
		EXPECT_TRUE(d.rules().empty());
		EXPECT_TRUE(d.sources({}, {16, 16}).empty());
	}

	TEST(PrefabDistributionTest, WeightsAndJitterUseStableSeedRuleAndWorldGrid)
	{
		auto collect = [](unsigned seed) {
			spk::World::Biome::Registry registry;
			registry.add<TestBiome>("woods", TestBiome::PrefabRuleContainer{rule()});
			Distribution d(seed);
			d.bind(&registry);
			std::vector<std::tuple<int, int, bool>> values;
			for (int x = -10; x <= 10; ++x)
			{
				for (int z = -10; z <= 10; ++z)
				{
					d.visit(0, {x, z}, {7, 11}, [&](const auto &c) {
						EXPECT_GE(c.position.x, x * 7 - 5);
						EXPECT_LE(c.position.x, x * 7 + 5);
						EXPECT_GE(c.position.z, z * 11 + 7);
						EXPECT_LE(c.position.z, z * 11 + 19);
						values.emplace_back(c.position.x, c.position.z, c.choice.prefab.volume().idAt({}) == 2);
					});
				}
			}
			return values;
		};
		const auto values = collect(17);
		EXPECT_EQ(values, collect(17));
		EXPECT_NE(values, collect(18));
		const auto heavy = std::ranges::count_if(values, [](auto v) {
			return std::get<2>(v);
		});
		EXPECT_NEAR(double(heavy) / values.size(), 0.75, 0.04);
	}
	TEST(PrefabDistributionTest, IncomingSourcesCoverIndependentForwardScatterForAsymmetricAssets)
	{
		spk::Voxel::Volume::Builder volume({12, 1, 4});
		Asset::Builder model(volume.build());
		model.setAnchor({-5, 0, 9});
		auto r = rule();
		r.choices = {{model.build(), 1}, {model.build(), 3}};
		spk::World::Biome::Registry registry;
		registry.add<TestBiome>("woods", TestBiome::PrefabRuleContainer{r});
		Distribution d(99, Distribution::Region{{-4, -4}, {4, 4}});
		d.bind(&registry);
		const spk::Vector2Int size{7, 11};
		const auto sources = d.sources({-1, -1}, size);
		ASSERT_TRUE(std::ranges::is_sorted(sources));
		EXPECT_EQ(std::set(sources.begin(), sources.end()).size(), sources.size());
		for (int x = -4; x <= 4; ++x)
		{
			for (int z = -4; z <= 4; ++z)
			{
				d.visit(0, {x, z}, size, [&](const auto &c) {
					for (int i = 0; i < 12; ++i)
					{
						for (int k = 0; k < 4; ++k)
						{
							int dx = i + 5, dz = k - 9;
							for (int turn = 0; turn < int(c.rotation) / 90; ++turn)
							{
								const auto temp = dx;
								dx = dz;
								dz = -temp;
							}
							auto wx = c.position.x + dx, wz = c.position.z + dz;
							if (wx >= -7 && wx < 0 && wz >= -11 && wz < 0)
							{
								EXPECT_TRUE(std::ranges::binary_search(sources, spk::Vector2Int{x, z}));
							}
						}
					}
				});
			}
		}
	}
}
