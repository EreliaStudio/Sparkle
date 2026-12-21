#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <type_traits>

#include "simulation/world/biome.hpp"
#include "simulation/world/surface_biome.hpp"

namespace
{
	class ConstantBiome : public spk::World::SurfaceBiome
	{
	private:
		float _height;

	public:
		explicit ConstantBiome(float height) :
			_height(height)
		{
		}

		float groundHeight(const spk::Vector2 &) const override
		{
			return _height;
		}
	};

	using Influence = spk::World::SurfaceBiome::Influence;

	static_assert(std::is_aggregate_v<Influence>);
	static_assert(std::is_aggregate_v<Influence::Cell<2>>);
	static_assert(std::is_copy_assignable_v<Influence>);
	static_assert(std::has_virtual_destructor_v<spk::World::Biome>);
	static_assert(std::is_abstract_v<spk::World::SurfaceBiome>);
}

TEST(BiomeTest, SurfaceBiomeSuppliesAbsoluteContinuousHeight)
{
	ConstantBiome biome(24.5f);
	const spk::World::SurfaceBiome &surface = biome;
	EXPECT_FLOAT_EQ(surface.groundHeight({-12.0f, 8.0f}), 24.5f);

	const Influence influence;
	EXPECT_EQ(influence.biome, nullptr);
	EXPECT_FLOAT_EQ(influence.weight, 0.0f);
}

TEST(BiomeTest, NormalizationPreservesAllSlots)
{
	ConstantBiome forest(10.0f);
	ConstantBiome mountain(100.0f);
	ConstantBiome desert(20.0f);
	ConstantBiome plain(0.0f);
	Influence::Cell<5> cell{{{{&forest, 3.0f}, {}, {&mountain, 5.0f}, {&plain, 0.0f}, {&desert, 2.0f}}}};
	cell.normalize();

	EXPECT_EQ(cell[0].biome, &forest);
	EXPECT_FLOAT_EQ(cell[0].weight, 0.3f);
	EXPECT_EQ(cell[1].biome, nullptr);
	EXPECT_FLOAT_EQ(cell[1].weight, 0.0f);
	EXPECT_EQ(cell[2].biome, &mountain);
	EXPECT_FLOAT_EQ(cell[2].weight, 0.5f);
	EXPECT_EQ(cell[3].biome, &plain);
	EXPECT_FLOAT_EQ(cell[3].weight, 0.0f);
	EXPECT_EQ(cell[4].biome, &desert);
	EXPECT_FLOAT_EQ(cell[4].weight, 0.2f);
}

TEST(BiomeTest, EmptyAndZeroSumCellsRemainUnchanged)
{
	ConstantBiome first(0.0f);
	ConstantBiome second(1.0f);
	Influence::Cell<2> empty{};
	empty.normalize();
	for (const auto &influence : empty)
	{
		EXPECT_EQ(influence.biome, nullptr);
		EXPECT_FLOAT_EQ(influence.weight, 0.0f);
	}

	Influence::Cell<3> zero{{{{&first, 0.0f}, {}, {&second, 0.0f}}}};
	zero.normalize();
	EXPECT_EQ(zero[0].biome, &first);
	EXPECT_FLOAT_EQ(zero[0].weight, 0.0f);
	EXPECT_EQ(zero[1].biome, nullptr);
	EXPECT_FLOAT_EQ(zero[1].weight, 0.0f);
	EXPECT_EQ(zero[2].biome, &second);
	EXPECT_FLOAT_EQ(zero[2].weight, 0.0f);
}

TEST(BiomeTest, SinglePositiveWeightBecomesOne)
{
	ConstantBiome biome(0.0f);
	Influence::Cell<2> cell{{{{}, {&biome, 3.0f}}}};
	cell.normalize();
	EXPECT_EQ(cell[1].biome, &biome);
	EXPECT_FLOAT_EQ(cell[1].weight, 1.0f);
}

TEST(BiomeTest, NormalizationAccumulatesInDouble)
{
	ConstantBiome first(0.0f);
	ConstantBiome second(0.0f);
	const float maximum = std::numeric_limits<float>::max();
	Influence::Cell<2> cell{{{{&first, maximum}, {&second, maximum}}}};
	cell.normalize();
	EXPECT_FLOAT_EQ(cell[0].weight, 0.5f);
	EXPECT_FLOAT_EQ(cell[1].weight, 0.5f);
}

TEST(BiomeTest, RejectsInvalidWeightsBeforeModifyingTheCell)
{
	ConstantBiome first(0.0f);
	ConstantBiome second(0.0f);
	const float infinity = std::numeric_limits<float>::infinity();
	const float nan = std::numeric_limits<float>::quiet_NaN();
	for (const Influence invalid : std::array<Influence, 7>{
			 Influence{nullptr, 1.0f}, Influence{nullptr, -1.0f}, Influence{nullptr, infinity}, Influence{nullptr, nan}, Influence{&second, -1.0f}, Influence{&second, infinity}, Influence{&second, nan}})
	{
		Influence::Cell<2> cell{{{{&first, 3.0f}, invalid}}};
		EXPECT_THROW(cell.normalize(), spk::Exception);
		EXPECT_FLOAT_EQ(cell[0].weight, 3.0f);
		EXPECT_EQ(cell[0].biome, &first);
	}
}

TEST(BiomeTest, RejectsDuplicateBiomeEvenAtZeroWeight)
{
	ConstantBiome biome(0.0f);
	Influence::Cell<3> cell{{{{&biome, 0.0f}, {}, {&biome, 0.0f}}}};
	EXPECT_THROW(cell.normalize(), spk::Exception);

	cell[0].weight = 3.0f;
	EXPECT_THROW(cell.normalize(), spk::Exception);
	EXPECT_FLOAT_EQ(cell[0].weight, 3.0f);
}
