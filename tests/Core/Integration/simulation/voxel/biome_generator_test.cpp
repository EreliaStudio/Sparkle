#include <gtest/gtest.h>
#include <random>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <future>
#include <limits>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "simulation/world/local_chunk_requester.hpp"
#include "simulation/world/voxel/biome_generator.hpp"
#include "simulation/world/voxel/chunk.hpp"
#include "threading/worker_pool.hpp"

namespace
{
	using Chunk = spk::World::Voxel::Chunk<16, 16, 16>;

	using Influence = spk::World::SurfaceBiome::Influence;
	using DefaultGenerationData = spk::World::Voxel::Biome::Generator<Chunk>::Data;
	static_assert(std::is_same_v<Influence::Cell<>, Influence::Cell<4>>);
	static_assert(std::is_same_v<Influence::Grid<>, Influence::Grid<4>>);
	static_assert(std::is_same_v<DefaultGenerationData, spk::World::Voxel::Biome::Generator<Chunk, 4>::Data>);
	static_assert(std::is_same_v<DefaultGenerationData, spk::World::Voxel::Biome::GenerationData<4>>);
	static_assert(std::is_same_v<decltype(std::declval<const DefaultGenerationData &>().world()), const DefaultGenerationData::World &>);
	static_assert(std::is_same_v<decltype(std::declval<DefaultGenerationData &>().column(spk::Vector2Int{})), DefaultGenerationData::Column &>);
	static_assert(std::is_same_v<decltype(std::declval<DefaultGenerationData &>().chunk(spk::World::ChunkCoordinate{})), DefaultGenerationData::Chunk &>);
	static_assert(std::is_same_v<spk::World::Voxel::Biome::Generator<Chunk>, spk::World::Voxel::Biome::Generator<Chunk, 4>>);
	static_assert(std::is_same_v<spk::World::SurfaceBiomeDistributionPass<Chunk, DefaultGenerationData, int>, spk::World::SurfaceBiomeDistributionPass<Chunk, DefaultGenerationData, int, 4>>);
	static_assert(std::is_same_v<spk::World::SurfaceHeightCombinationPass<Chunk, DefaultGenerationData>, spk::World::SurfaceHeightCombinationPass<Chunk, DefaultGenerationData, 4>>);
	static_assert(std::is_same_v<spk::World::Voxel::Strata::GenerationPass<Chunk, DefaultGenerationData>, spk::World::Voxel::Strata::GenerationPass<Chunk, DefaultGenerationData, 4>>);

	const spk::Voxel::Definition::Registry &registry()
	{
		static const auto value = []() {
			spk::Voxel::Shape::Builder shape;
			shape.addSlot("surface");
			const auto definition = spk::Voxel::Definition(shape.build(), {{"surface", {"terrain"}}});
			spk::Voxel::Definition::Registry::Builder builder;
			for (std::uint32_t id = 1; id <= 4; ++id)
			{
				builder.add(id, definition);
			}
			return builder.build();
		}();
		return value;
	}

	class Biome : public spk::World::Voxel::Biome
	{
	public:
		Biome()
		{
			Stratum surface;
			surface.materials = {{1, 1}};
			strata().push_back(surface);
			Stratum soil;
			soil.thickness = Stratum::Thickness::Fixed{2};
			soil.materials = {{2, 1}};
			strata().push_back(soil);
			Stratum deep;
			deep.thickness = Stratum::Thickness::Infinite{};
			deep.materials = {{3, 1}};
			strata().push_back(deep);
		}

		explicit Biome(StratumContainer layers, PrefabRuleContainer rules = {})
		{
			strata() = std::move(layers);
			prefabRules() = std::move(rules);
		}

		float groundHeight(const spk::Vector2 &) const override
		{
			return 17.75f;
		}
	};

	using SingleBiomeData = const spk::World::SurfaceBiome *;

	class Generator : public spk::World::Voxel::Biome::Generator<Chunk, 1>
	{
	private:
		class SingleBiomeDistributionPass final : public DistributionPass<SingleBiomeData>
		{
		protected:
			SingleBiomeData _prepareDistribution(const spk::World::Biome::Registry &registry) const override
			{
				++preparations;
				const auto *biome = dynamic_cast<const spk::World::SurfaceBiome *>(registry.get("terrain"));
				if (biome == nullptr)
				{
					throw spk::Exception("Missing surface biome");
				}
				return biome;
			}

			void _distribute(const spk::Vector2 &, const SingleBiomeData &biome, Cell &cell) const override
			{
				++samples;
				cell[0] = {biome, 1};
			}

		public:
			mutable std::atomic<int> samples{0};
			mutable std::atomic<int> preparations{0};

			explicit SingleBiomeDistributionPass(float scale)
			{
				setScale(scale);
			}
		};

		spk::World::Biome::Registry _biomes;
		SingleBiomeDistributionPass &_distributionPass;
		std::atomic<const Data *> _observedData{nullptr};

	protected:
		bool _prepareGenerationData(const spk::World::ChunkCoordinate &coordinate, Data &data) override
		{
			const bool prepared = spk::World::Voxel::Biome::Generator<Chunk, 1>::_prepareGenerationData(coordinate, data);
			_observedData.store(&data);
			return prepared;
		}

	public:
		std::atomic<int> &samples;
		std::atomic<int> &preparations;

		[[nodiscard]] std::size_t activeChunkCount() const
		{
			return _observedData.load()->activeChunkCount();
		}

		[[nodiscard]] std::size_t columnCount() const
		{
			return _observedData.load()->columnCount();
		}

		explicit Generator(float scale = 1.0f, Biome::StratumContainer layers = Biome().strata(), Biome::PrefabRuleContainer rules = {}) :
			_distributionPass(addPass<SingleBiomeDistributionPass>(scale)),
			samples(_distributionPass.samples),
			preparations(_distributionPass.preparations)
		{
			_biomes.add<Biome>("terrain", std::move(layers), std::move(rules));
			bind(&_biomes);
			bind(&registry());
			addPass<CombinationPass>(HeightCombination::Weighted);
			addPass<StrataGeneration>();
			addPass<Application>();
		}
	};

	class AlternateBiome final : public Biome
	{
	public:
		AlternateBiome()
		{
			strata().front().materials = {{4, 1}};
		}

		float groundHeight(const spk::Vector2 &) const override
		{
			return 5.75f;
		}
	};

	class AlternateGenerator final : public spk::World::Voxel::Biome::Generator<Chunk, 1>
	{
	private:
		class AlternateDistributionPass final : public DistributionPass<SingleBiomeData>
		{
		protected:
			SingleBiomeData _prepareDistribution(const spk::World::Biome::Registry &registry) const override
			{
				const auto *biome = dynamic_cast<const spk::World::SurfaceBiome *>(registry.get("terrain"));
				if (biome == nullptr)
				{
					throw spk::Exception("Missing surface biome");
				}
				return biome;
			}

			void _distribute(const spk::Vector2 &, const SingleBiomeData &biome, Cell &cell) const override
			{
				cell[0] = {biome, 1.0f};
			}
		};

		spk::World::Biome::Registry _biomes;

	public:
		AlternateGenerator()
		{
			_biomes.add<AlternateBiome>("terrain");
			bind(&_biomes);
			addPass<AlternateDistributionPass>();
			addPass<CombinationPass>(HeightCombination::Dominant);
			addPass<StrataGeneration>();
			addPass<Application>();
		}
	};

	class MixedGenerator final : public spk::World::Voxel::Biome::Generator<Chunk, 2>
	{
	private:
		struct DistributionData
		{
			const spk::World::SurfaceBiome *first;
			const spk::World::SurfaceBiome *second;
		};

		class MixedDistributionPass final : public DistributionPass<DistributionData>
		{
		protected:
			DistributionData _prepareDistribution(const spk::World::Biome::Registry &registry) const override
			{
				const auto *first = dynamic_cast<const spk::World::SurfaceBiome *>(registry.get("first"));
				const auto *second = dynamic_cast<const spk::World::SurfaceBiome *>(registry.get("second"));
				if (first == nullptr || second == nullptr)
				{
					throw spk::Exception("Missing surface biome");
				}
				return {first, second};
			}

			void _distribute(const spk::Vector2 &, const DistributionData &data, Cell &cell) const override
			{
				cell[0] = {data.first, 0.8f};
				cell[1] = {data.second, 0.2f};
			}
		};

		spk::World::Biome::Registry _biomes;

	public:
		explicit MixedGenerator(BiomeSelection selection, std::uint32_t seed)
		{
			Biome first;
			Biome second;
			for (auto &stratum : first.strata())
			{
				stratum.materials = {{1, 1}};
			}
			for (auto &stratum : second.strata())
			{
				stratum.materials = {{4, 1}};
			}
			_biomes.add<Biome>("first", std::move(first.strata()));
			_biomes.add<Biome>("second", std::move(second.strata()));
			bind(&_biomes);
			bind(&registry());
			addPass<MixedDistributionPass>();
			addPass<CombinationPass>(HeightCombination::Weighted);
			addPass<StrataGeneration>(selection, seed);
			addPass<Application>();
		}
	};

	std::uint32_t idAt(const Chunk &chunk, std::uint32_t x, std::uint32_t y, std::uint32_t z)
	{
		return spk::Voxel::Volume::PackedCell::definitionId(chunk.volume().atRaw({x, y, z}));
	}
}

TEST(VoxelBiomeGeneratorTest, StrataApplicationSupportsIndependentGenerationData)
{
	using Strata = spk::World::Voxel::Strata;
	using Coordinate = spk::World::ChunkCoordinate;

	struct Data
	{
		spk::Voxel::Volume::Builder volume{spk::Vector3UInt{Chunk::Size}};
		Strata::Grid::Lease profiles = Strata::Grid::obtain({16, 16});

		void flush()
		{
		}
	};

	class Pass : public Strata::ApplicationPass<Chunk, Data>
	{
	protected:
		spk::Voxel::Volume::Builder &_builder(const Coordinate &coordinate, Data &data) override
		{
			EXPECT_EQ(coordinate, (Coordinate{0, 1, 0}));
			return data.volume;
		}

		const Strata::Grid &_strataGrid(const Coordinate &coordinate, const Data &data) override
		{
			EXPECT_EQ(coordinate, (Coordinate{0, 1, 0}));
			return *data.profiles;
		}
	};

	Data data;
	data.volume.bind(registry());
	data.volume.set({0, 2, 0}, 4);
	Biome biome;
	for (auto &&[position, instance] : *data.profiles)
	{
		data.profiles->resolve(instance, biome, {static_cast<float>(position.x), static_cast<float>(position.y)}, 17.75);
	}

	Pass pass;
	pass.compute({0, 1, 0}, data);
	Chunk chunk;
	chunk.setVolume(data.volume.build());
	EXPECT_EQ(idAt(chunk, 0, 0, 0), 2u);
	EXPECT_EQ(idAt(chunk, 0, 1, 0), 1u);
	EXPECT_EQ(idAt(chunk, 0, 2, 0), 4u);
	EXPECT_EQ(idAt(chunk, 0, 3, 0), 0u);
}

TEST(VoxelBiomeGeneratorTest, DistributionPreparationIsLocalToEachUncachedColumn)
{
	Generator generator;
	ASSERT_TRUE(generator.generate({0, 0, 0}));
	EXPECT_EQ(generator.preparations.load(), 1);
	EXPECT_EQ(generator.samples.load(), 289);
	ASSERT_TRUE(generator.generate({0, 1, 0}));
	EXPECT_EQ(generator.preparations.load(), 1);
	auto first = std::async(std::launch::async, [&] {
		return generator.generate({1, 0, 0});
	});
	auto second = std::async(std::launch::async, [&] {
		return generator.generate({-1, 0, 0});
	});
	ASSERT_TRUE(first.get());
	ASSERT_TRUE(second.get());
	EXPECT_EQ(generator.preparations.load(), 3);
	EXPECT_EQ(generator.samples.load(), 867);
	generator.flush();
	ASSERT_TRUE(generator.generate({0, 0, 0}));
	EXPECT_EQ(generator.preparations.load(), 4);
}

TEST(VoxelBiomeGeneratorTest, PlacementIsConfiguredByConcreteRecipe)
{
	static_assert(!std::is_default_constructible_v<spk::World::Voxel::Biome::Generator<Chunk, 1>>);

	Generator generator;
	ASSERT_TRUE(generator.generate({0, 0, 0}));
	EXPECT_EQ(generator.samples.load(), 289);
	ASSERT_TRUE(generator.generate({0, 1, 0}));
	EXPECT_EQ(generator.samples.load(), 289);
}

TEST(VoxelBiomeGeneratorTest, SeparateRecipesOwnTheirDistributionAndHeightMode)
{
	Generator first;
	AlternateGenerator second;
	second.bind(&registry());

	const auto firstChunk = first.generate({0, 0, 0});
	const auto secondChunk = second.generate({0, 0, 0});
	ASSERT_TRUE(firstChunk);
	ASSERT_TRUE(secondChunk);
	EXPECT_EQ(idAt(*firstChunk, 0, 15, 0), 2u);
	EXPECT_EQ(idAt(*secondChunk, 0, 5, 0), 4u);
	EXPECT_EQ(idAt(*secondChunk, 0, 6, 0), 0u);

	const auto firstUpper = first.generate({0, 1, 0});
	const auto secondUpper = second.generate({0, 1, 0});
	ASSERT_TRUE(firstUpper);
	ASSERT_TRUE(secondUpper);
	EXPECT_EQ(idAt(*firstUpper, 0, 1, 0), 1u);
	EXPECT_EQ(idAt(*secondUpper, 0, 1, 0), 0u);
	EXPECT_EQ(first.samples.load(), 289);
}

TEST(VoxelBiomeGeneratorTest, WeightedBiomeSelectionIsSeededAndSharedByVerticalStrata)
{
	using Selection = MixedGenerator::BiomeSelection;
	MixedGenerator dominant(Selection::Dominant, 42);
	MixedGenerator weighted(Selection::Weighted, 42);
	MixedGenerator sameSeed(Selection::Weighted, 42);
	MixedGenerator otherSeed(Selection::Weighted, 43);
	std::size_t firstCount = 0;
	std::size_t changedCount = 0;
	for (const int cx : {-2, -1, 0, 1})
	{
		const auto d = dominant.generate({cx, 1, -1});
		const auto upper = weighted.generate({cx, 1, -1});
		const auto lower = weighted.generate({cx, 0, -1});
		const auto other = otherSeed.generate({cx, 1, -1});
		ASSERT_TRUE(d && upper && lower && other);
		for (std::uint32_t z = 0; z < 16; ++z)
		{
			for (std::uint32_t x = 0; x < 16; ++x)
			{
				const auto id = idAt(*upper, x, 1, z);
				EXPECT_EQ(idAt(*d, x, 1, z), 1u);
				EXPECT_TRUE(id == 1u || id == 4u);
				EXPECT_EQ(idAt(*lower, x, 0, z), id);
				EXPECT_EQ(idAt(*upper, x, 2, z), 0u);
				firstCount += id == 1u;
				changedCount += id != idAt(*other, x, 1, z);
			}
		}
	}
	EXPECT_GT(firstCount, 740u);
	EXPECT_LT(firstCount, 890u);
	EXPECT_GT(changedCount, 100u);

	weighted.flush();
	for (const int cx : {1, 0, -1, -2})
	{
		auto concurrentLower = std::async(std::launch::async, [&] {
			return sameSeed.generate({cx, 0, -1});
		});
		const auto upper = sameSeed.generate({cx, 1, -1});
		const auto lower = concurrentLower.get();
		const auto regenerated = weighted.generate({cx, 1, -1});
		ASSERT_TRUE(upper && lower && regenerated);
		for (std::uint32_t z = 0; z < 16; ++z)
		{
			for (std::uint32_t x = 0; x < 16; ++x)
			{
				const auto id = idAt(*regenerated, x, 1, z);
				EXPECT_EQ(idAt(*upper, x, 1, z), id);
				EXPECT_EQ(idAt(*lower, x, 0, z), id);
			}
		}
	}
}

TEST(VoxelBiomeGeneratorTest, RegistryBindingIsRequiredAndCanBeDetached)
{
	Generator generator;
	generator.bind(static_cast<const spk::Voxel::Definition::Registry *>(nullptr));
	EXPECT_THROW((void)generator.generate({0, 0, 0}), spk::Exception);
	EXPECT_EQ(generator.samples.load(), 0);
	generator.bind(&registry());
	const auto first = generator.generate({0, 0, 0});
	ASSERT_TRUE(first);
	EXPECT_EQ(generator.samples.load(), 289);
	generator.bind(static_cast<const spk::Voxel::Definition::Registry *>(nullptr));
	EXPECT_THROW((void)generator.generate({0, 1, 0}), spk::Exception);
	generator.bind(&registry());
	const auto second = generator.generate({0, 1, 0});
	ASSERT_TRUE(second);
	EXPECT_EQ(generator.samples.load(), 578);
}

TEST(BiomeRegistryTest, OwnsPolymorphicBiomesAndKeepsAddressesStable)
{
	using Registry = spk::World::Biome::Registry;
	static_assert(std::is_same_v<decltype(std::declval<Registry &>().add<Biome>("terrain")), const spk::World::Biome *>);
	Registry biomes;
	EXPECT_EQ(biomes.get("missing"), nullptr);
	const auto *first = biomes.add<Biome>("terrain");
	ASSERT_NE(dynamic_cast<const spk::World::SurfaceBiome *>(first), nullptr);
	EXPECT_EQ(biomes.get("terrain"), first);
	EXPECT_TRUE(biomes.contains("terrain"));
	EXPECT_THROW(biomes.add<AlternateBiome>("terrain"), spk::Exception);
	for (int i = 0; i < 128; ++i)
	{
		biomes.add<spk::World::Biome>(std::to_string(i));
	}
	EXPECT_EQ(biomes.size(), 129u);
	EXPECT_EQ(biomes.get("terrain"), first);
	EXPECT_EQ(dynamic_cast<const spk::World::SurfaceBiome *>(biomes.get("0")), nullptr);
}

TEST(VoxelBiomeGeneratorTest, BiomeRegistryRebindingInvalidatesCachedColumns)
{
	spk::World::Biome::Registry alternate;
	alternate.add<AlternateBiome>("terrain");
	spk::World::Biome::Registry invalid;
	invalid.add<spk::World::Biome>("terrain");
	Generator generator;
	const auto first = generator.generate({0, 0, 0});
	ASSERT_TRUE(first);
	EXPECT_EQ(idAt(*first, 0, 15, 0), 2u);
	generator.bind(&alternate);
	EXPECT_EQ(generator.columnCount(), 0u);
	const auto second = generator.generate({0, 0, 0});
	ASSERT_TRUE(second);
	EXPECT_EQ(idAt(*second, 0, 5, 0), 4u);
	EXPECT_EQ(idAt(*second, 0, 6, 0), 0u);
	generator.bind(static_cast<const spk::World::Biome::Registry *>(nullptr));
	EXPECT_THROW((void)generator.generate({0, 0, 0}), spk::Exception);
	generator.bind(&invalid);
	EXPECT_THROW((void)generator.generate({0, 0, 0}), spk::Exception);
	EXPECT_EQ(generator.activeChunkCount(), 0u);
}

TEST(VoxelBiomeGeneratorTest, VerticalStackSharesDistributionAndAppliesStrata)
{
	Generator generator;
	auto first = std::async(std::launch::async, [&] {
		return generator.generate({-2, 0, -1});
	});
	auto second = std::async(std::launch::async, [&] {
		return generator.generate({-2, 1, -1});
	});
	const auto lower = first.get();
	const auto upper = second.get();
	ASSERT_TRUE(lower.has_value());
	ASSERT_TRUE(upper.has_value());
	EXPECT_EQ(generator.samples.load(), 289);
	EXPECT_EQ(idAt(*lower, 0, 14, 0), 3u);
	EXPECT_EQ(idAt(*lower, 0, 15, 0), 2u);
	EXPECT_EQ(idAt(*upper, 0, 0, 0), 2u);
	EXPECT_EQ(idAt(*upper, 0, 1, 0), 1u);
	EXPECT_EQ(idAt(*upper, 0, 2, 0), 0u);
	ASSERT_TRUE(generator.generate({-2, 1, -1}).has_value());
	EXPECT_EQ(generator.samples.load(), 289);
	EXPECT_EQ(generator.activeChunkCount(), 0u);
	generator.flush();
	EXPECT_EQ(generator.columnCount(), 0u);
	ASSERT_TRUE(generator.generate({-2, 1, -1}).has_value());
	EXPECT_EQ(generator.samples.load(), 578);
}

TEST(VoxelBiomeGeneratorTest, StandardPipelineAcceptsSurfaceAndChunkPassesInOrder)
{
	using Data = Generator::Data;
	using Coordinate = spk::World::ChunkCoordinate;

	class SurfaceProbe : public spk::World::SurfacePass<Chunk, Data>
	{
	private:
		std::vector<int> &_trace;

	protected:
		std::uint64_t mask() const override
		{
			return 16;
		}
		std::uint64_t dependencyMask() const override
		{
			return 4;
		}
		spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &coordinate, Context &context) override
		{
			auto &data = context.data();
			EXPECT_EQ(coordinate, (spk::Vector2Int{3, -2}));
			const auto &column = std::as_const(data).column(coordinate);
			EXPECT_TRUE(static_cast<bool>(column.influences));
			EXPECT_TRUE(static_cast<bool>(column.heights));
			EXPECT_TRUE(static_cast<bool>(column.strata));
			_trace.push_back(1);
			_trace.push_back(3);
			co_return;
		}

	public:
		explicit SurfaceProbe(std::vector<int> &trace) :
			_trace(trace)
		{
		}
	};

	class ChunkProbe : public Generator::Pass
	{
	private:
		std::vector<int> &_trace;

	public:
		explicit ChunkProbe(std::vector<int> &trace) :
			_trace(trace)
		{
		}

		std::uint64_t mask() const override
		{
			return 32;
		}
		std::uint64_t dependencyMask() const override
		{
			return 8;
		}
		spk::Task<void>::Routine apply(const Coordinate &coordinate, Context &context) override
		{
			auto &data = context.data();
			// Appended passes execute after the built-in voxel application pass.
			data.chunk(coordinate).builder.set({0, 0, 0}, 4);
			EXPECT_EQ(coordinate.x, 3);
			EXPECT_EQ(coordinate.z, -2);
			_trace.push_back(2);
			co_return;
		}
	};

	Generator generator;
	std::vector<int> trace;
	generator.addPass<SurfaceProbe>(trace);
	generator.addPass<ChunkProbe>(trace);
	const auto first = generator.generate({3, 0, -2});
	const auto second = generator.generate({3, 1, -2});
	ASSERT_TRUE(first && second);
	EXPECT_EQ(idAt(*first, 0, 0, 0), 4u);
	EXPECT_EQ(idAt(*second, 0, 0, 0), 4u);
	EXPECT_EQ(trace, (std::vector<int>{1, 3, 2, 2}));
	generator.flush();
	ASSERT_TRUE(generator.generate({3, 2, -2}));
	EXPECT_EQ(trace, (std::vector<int>{1, 3, 2, 2, 1, 3, 2}));
}

TEST(VoxelBiomeGeneratorTest, FailedSurfacePassDoesNotPublishPartialColumn)
{
	class FailingPass : public Generator::SurfacePass
	{
	private:
		bool _first = true;

	protected:
		std::uint64_t mask() const override
		{
			return 16;
		}
		std::uint64_t dependencyMask() const override
		{
			return 2;
		}
		spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &coordinate, Context &context) override
		{
			auto &data = context.data();
			auto &column = data.column(coordinate);
			auto &height = column.heights->sample({0, 0});
			EXPECT_FLOAT_EQ(height, 17.75f);
			if (std::exchange(_first, false))
			{
				auto scratch = height + 1.0f;
				EXPECT_FLOAT_EQ(scratch, 18.75f);
				throw spk::Exception("Injected surface failure");
			}
			co_return;
		}
	};

	Generator generator;
	generator.insertPass<FailingPass>(2);
	EXPECT_THROW((void)generator.generate({0, 0, 0}), spk::Exception);
	EXPECT_EQ(generator.activeChunkCount(), 0u);
	EXPECT_EQ(generator.samples.load(), 289);
	ASSERT_TRUE(generator.generate({0, 0, 0}));
	EXPECT_EQ(generator.samples.load(), 289);
	ASSERT_TRUE(generator.generate({0, 1, 0}));
	EXPECT_EQ(generator.samples.load(), 289);
}

TEST(VoxelBiomeGeneratorTest, FiniteStrataAndCustomMaterialSelection)
{
	Biome biome;
	biome.strata().resize(1);
	auto &stratum = biome.strata().front();
	stratum.thickness = Biome::Stratum::Thickness::Fixed{2};
	stratum.materials = {{1, 1}, {4, 3}};
	stratum.distribution = Biome::Stratum::Distribution::Custom{[](const spk::Vector2 &position) {
		return position.x < 0 ? 0.0f : 1.0f;
	}};
	biome.sampleStrata({-1, 0}, [](const auto &layer) {
		EXPECT_EQ(layer.voxelID, 1u);
		EXPECT_EQ(layer.thickness, 2u);
	});
	biome.sampleStrata({1, 0}, [](const auto &layer) {
		EXPECT_EQ(layer.voxelID, 4u);
		EXPECT_EQ(layer.thickness, 2u);
	});
	stratum.materials[0].voxelID = 0;
	EXPECT_THROW(biome.sampleStrata({0, 0}, [](const auto &) {
	}),
				 spk::Exception);
}

namespace
{
	using Stratum = Biome::Stratum;
	using Layer = Biome::Layer;

	std::vector<Layer> sampled(const Biome &biome, const spk::Vector2 &position)
	{
		std::vector<Layer> layers;
		biome.sampleStrata(position, [&](Layer layer) {
			layers.push_back(layer);
		});
		return layers;
	}

	void configurePerlin(Stratum &stratum, std::uint32_t seed, float frequency)
	{
		stratum.distribution = Stratum::Distribution::Perlin{};
		std::get<Stratum::Distribution::Perlin>(stratum.distribution).noise.setSeed(seed);
		std::get<Stratum::Distribution::Perlin>(stratum.distribution).noise.setFrequency(frequency);
		std::get<Stratum::Distribution::Perlin>(stratum.distribution).noise.setOctaves(1);
	}
}

TEST(VoxelBiomeGeneratorTest, PerlinMaterialSelectionMatchesWeightedThresholds)
{
	Biome biome;
	biome.strata().resize(1);
	auto &stratum = biome.strata().front();
	stratum.materials = {{1, 2}, {2, 1}, {3, 2}, {4, 0}};
	configurePerlin(stratum, 437, 0.073f);
	std::set<std::uint32_t> materials;
	for (int z = -32; z < 32; ++z)
	{
		for (int x = -32; x < 32; ++x)
		{
			const spk::Vector2 p{static_cast<float>(x), static_cast<float>(z)};
			const double value = std::get<Stratum::Distribution::Perlin>(stratum.distribution).noise.sample2D(p.x, p.y);
			const auto expected = value * 5 < 2 ? 1u : value * 5 < 3 ? 2u
																	 : 3u;
			const auto result = sampled(biome, p);
			ASSERT_EQ(result.size(), 1u);
			EXPECT_EQ(result.front().voxelID, expected);
			materials.insert(result.front().voxelID);
		}
	}
	EXPECT_EQ(materials, (std::set<std::uint32_t>{1, 2, 3}));
}

TEST(VoxelBiomeGeneratorTest, WeightedDistributionIsDeterministicAndHonorsZeroWeights)
{
	Biome biome;
	biome.strata().resize(1);
	auto &stratum = biome.strata().front();
	stratum.materials = {{1, 3}, {2, 1}, {4, 0}};
	stratum.distribution = Stratum::Distribution::Weighted{928};
	std::vector<std::uint32_t> expected;
	int count = 0;
	for (int i = -2048; i < 2048; ++i)
	{
		const auto result = sampled(biome, {static_cast<float>(i), -17});
		const auto id = result.front().voxelID;
		ASSERT_TRUE(id == 1 || id == 2);
		count += id == 2;
		expected.push_back(id);
	}
	EXPECT_GT(count, 800);
	EXPECT_LT(count, 1250);
	for (int i = 2047; i >= -2048; --i)
	{
		EXPECT_EQ(sampled(biome, {static_cast<float>(i), -17}).front().voxelID, expected[static_cast<std::size_t>(i + 2048)]);
	}
	std::get<Stratum::Distribution::Weighted>(stratum.distribution).seed++;
	bool changed = false;
	for (int i = -128; i < 128; ++i)
	{
		changed |= sampled(biome, {static_cast<float>(i), -17}).front().voxelID != expected[static_cast<std::size_t>(i + 2048)];
	}
	EXPECT_TRUE(changed);
}

TEST(VoxelBiomeGeneratorTest, ThicknessNoiseIsIndependentOfMaterialNoise)
{
	Biome biome;
	biome.strata().resize(1);
	auto &stratum = biome.strata().front();
	stratum.materials = {{1, 1}, {2, 1}};
	stratum.thickness = Stratum::Thickness::Variable{2, 13, spk::Perlin{}};
	std::get<Stratum::Thickness::Variable>(stratum.thickness).noise.setSeed(31);
	std::get<Stratum::Thickness::Variable>(stratum.thickness).noise.setFrequency(0.069f);
	configurePerlin(stratum, 721, 0.19f);
	std::set<std::uint32_t> thicknesses;
	for (int z = -15; z <= 15; ++z)
	{
		for (int x = -15; x <= 15; ++x)
		{
			const spk::Vector2 p{static_cast<float>(x), static_cast<float>(z)};
			const auto result = sampled(biome, p).front();
			const double noise = std::get<Stratum::Thickness::Variable>(stratum.thickness).noise.sample2D(p.x, p.y);
			const auto expected = 2u + static_cast<std::uint32_t>(std::min(11.0, std::floor(noise * 12)));
			ASSERT_TRUE(result.thickness.has_value());
			EXPECT_EQ(*result.thickness, expected);
			thicknesses.insert(*result.thickness);
			const auto id = std::get<Stratum::Distribution::Perlin>(stratum.distribution).noise.sample2D(p.x, p.y) < 0.5f ? 1u : 2u;
			EXPECT_EQ(result.voxelID, id);
		}
	}
	EXPECT_GT(thicknesses.size(), 2u);
}

TEST(VoxelBiomeGeneratorTest, PerlinStrataAreAppliedToEveryVoxelAcrossVerticalAndHorizontalChunks)
{
	Biome biome;
	auto &strata = biome.strata();
	strata[1].thickness = Stratum::Thickness::Variable{1, 9, spk::Perlin{}};
	std::get<Stratum::Thickness::Variable>(strata[1].thickness).noise.setSeed(65);
	std::get<Stratum::Thickness::Variable>(strata[1].thickness).noise.setFrequency(0.077f);
	strata[1].materials = {{2, 1}, {4, 1}};
	configurePerlin(strata[1], 33, 0.12f);
	strata[2].materials = {{3, 1}, {4, 1}};
	configurePerlin(strata[2], 123, 0.09f);
	Generator generator(1.0f, strata);
	for (int cz : {-1, 0})
	{
		for (int cx : {-1, 0})
		{
			for (int cy : {1, -1, 0})
			{
				const auto chunk = generator.generate({cx, cy, cz});
				ASSERT_TRUE(chunk.has_value());
				for (std::uint32_t z = 0; z < 16; ++z)
				{
					for (std::uint32_t x = 0; x < 16; ++x)
					{
						const spk::Vector2 p{static_cast<float>(cx * 16 + static_cast<int>(x)), static_cast<float>(cz * 16 + static_cast<int>(z))};
						const auto layers = sampled(biome, p);
						for (std::uint32_t y = 0; y < 16; ++y)
						{
							int depth = 17 - (cy * 16 + static_cast<int>(y));
							std::uint32_t expected = 0;
							if (depth >= 0)
							{
								for (const auto &layer : layers)
								{
									if (!layer.thickness || depth < static_cast<int>(*layer.thickness))
									{
										expected = layer.voxelID;
										break;
									}
									depth -= static_cast<int>(*layer.thickness);
								}
							}
							ASSERT_EQ(idAt(*chunk, x, y, z), expected) << cx << "," << cy << "," << cz << " local " << x << "," << y << "," << z;
						}
					}
				}
			}
		}
	}
}

TEST(VoxelBiomeGeneratorTest, FiniteAndEmptyStrataLeaveUnfilledVoxels)
{
	Biome biome;
	biome.strata().resize(2);
	spk::World::Biome::Registry emptyBiomes;
	emptyBiomes.add<Biome>("terrain", Biome::StratumContainer{});
	Generator generator(1.0f, biome.strata());
	const auto lower = generator.generate({0, 0, 0});
	const auto upper = generator.generate({0, 1, 0});
	ASSERT_TRUE(lower && upper);
	EXPECT_EQ(idAt(*lower, 0, 14, 0), 0u);
	EXPECT_EQ(idAt(*lower, 0, 15, 0), 2u);
	EXPECT_EQ(idAt(*upper, 0, 0, 0), 2u);
	EXPECT_EQ(idAt(*upper, 0, 1, 0), 1u);
	EXPECT_EQ(idAt(*upper, 0, 2, 0), 0u);
	generator.bind(&emptyBiomes);
	const auto empty = generator.generate({0, 1, 0});
	ASSERT_TRUE(empty);
	for (std::uint32_t y = 0; y < 16; ++y)
	{
		EXPECT_EQ(idAt(*empty, 0, y, 0), 0u);
	}
}

TEST(VoxelBiomeGeneratorTest, InfiniteStratumCoversArbitrarilyDeepChunks)
{
	Biome biome;
	auto &strata = biome.strata();
	strata.erase(strata.begin(), strata.end() - 1);
	Generator generator(1.0f, strata);
	const auto deep = generator.generate({-8, -300, 7});
	ASSERT_TRUE(deep);
	EXPECT_EQ(idAt(*deep, 0, 0, 0), 3u);
	EXPECT_EQ(idAt(*deep, 15, 15, 15), 3u);
}

TEST(VoxelBiomeGeneratorTest, RejectsInvalidThicknessAndMaterialConfigurations)
{
	Biome biome;
	biome.strata().resize(1);
	auto &s = biome.strata().front();
	const auto sample = [&] {
		return sampled(biome, {0, 0});
	};
	s.materials.clear();
	EXPECT_THROW((void)sample(), spk::Exception);
	s.materials = {{1, 0}};
	EXPECT_THROW((void)sample(), spk::Exception);
	s.materials = {{1, -1}};
	EXPECT_THROW((void)sample(), spk::Exception);
	s.materials = {{1, std::numeric_limits<float>::quiet_NaN()}};
	EXPECT_THROW((void)sample(), spk::Exception);
	s.materials = {{spk::Voxel::Volume::PackedCell::MaxDefinitionId + 1u, 1}};
	EXPECT_THROW((void)sample(), spk::Exception);
	s.materials = {{1, 1}};
	s.thickness = Stratum::Thickness::Fixed{0};
	EXPECT_THROW((void)sample(), spk::Exception);
	s.thickness = Stratum::Thickness::Variable{4, 3, spk::Perlin{}};
	EXPECT_THROW((void)sample(), spk::Exception);
	s.thickness = Stratum::Thickness::Fixed{1};
	s.distribution = Stratum::Distribution::Custom{};
	EXPECT_THROW((void)sample(), spk::Exception);
	for (float value : {-0.01f, 1.01f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
	{
		s.distribution = Stratum::Distribution::Custom{[value](const spk::Vector2 &) {
			return value;
		}};
		EXPECT_THROW((void)sample(), spk::Exception);
	}
	s.distribution = Stratum::Distribution::Weighted{};
	s.thickness = Stratum::Thickness::Infinite{};
	biome.strata().push_back(Stratum{});
	EXPECT_THROW((void)sample(), spk::Exception);
}

TEST(VoxelBiomeGeneratorTest, DifferentGridScalesUseExpectedSampleCounts)
{
	for (const auto &[scale, expected] : std::array<std::pair<float, int>, 4>{{{0.5f, 1089}, {1, 289}, {2, 81}, {4, 25}}})
	{
		Generator generator(scale);
		const auto upper = generator.generate({-1, 1, 1});
		const auto lower = generator.generate({-1, 0, 1});
		ASSERT_TRUE(upper && lower);
		EXPECT_EQ(generator.samples.load(), expected);
		EXPECT_EQ(idAt(*upper, 15, 1, 15), 1u);
		EXPECT_EQ(idAt(*lower, 15, 15, 15), 2u);
	}
	EXPECT_THROW((void)Generator(3.0f), spk::Exception);
}

TEST(VoxelBiomeGeneratorTest, LocalRequesterReusesCachedColumnWithoutObserver)
{
	Generator generator;
	spk::WorkerPool workers(1);
	spk::World::LocalChunkRequester<Chunk, Generator::Data> requester(workers, generator);
	ASSERT_TRUE(generator.generate({0, 0, 0}));
	std::promise<void> unblock;
	auto gate = unblock.get_future().share();
	auto blocker = workers.submit([gate] {
		gate.wait();
		return 0;
	});
	auto upper = requester.request({0, 1, 0});
	unblock.set_value();
	EXPECT_EQ(blocker.get(), 0);
	ASSERT_TRUE(upper.get());
	EXPECT_EQ(generator.samples.load(), 289);
	ASSERT_TRUE(generator.generate({0, 0, 0}));
	EXPECT_EQ(generator.samples.load(), 289);
	EXPECT_EQ(generator.activeChunkCount(), 0u);
	generator.flush();
	ASSERT_TRUE(generator.generate({0, 0, 0}));
	EXPECT_EQ(generator.samples.load(), 578);
}

TEST(VoxelBiomeGeneratorTest, SimultaneousDuplicateCoordinatesAreRejectedWithoutErasingActiveScratch)
{
	class BlockingPass : public Generator::Pass
	{
	private:
		std::promise<void> &_entered;
		std::shared_future<void> _release;
		std::atomic<bool> _blocked{false};

	public:
		BlockingPass(std::promise<void> &entered, std::shared_future<void> release) :
			_entered(entered),
			_release(std::move(release))
		{
		}

		std::uint64_t mask() const override
		{
			return 64;
		}
		std::uint64_t dependencyMask() const override
		{
			return 0;
		}
		spk::Task<void>::Routine apply(const spk::World::ChunkCoordinate &, Context &) override
		{
			if (!_blocked.exchange(true))
			{
				_entered.set_value();
				_release.wait();
			}
			co_return;
		}
	};

	std::promise<void> entered;
	std::promise<void> release;
	spk::World::Biome::Registry otherBiomes;
	otherBiomes.add<AlternateBiome>("terrain");
	Generator generator;
	generator.addPass<BlockingPass>(entered, release.get_future().share());
	auto first = std::async(std::launch::async, [&] {
		return generator.generate({0, 0, 0});
	});
	entered.get_future().wait();
	EXPECT_EQ(generator.activeChunkCount(), 1u);
	EXPECT_THROW(generator.bind(&otherBiomes), spk::Exception);
	EXPECT_THROW((void)generator.generate({0, 0, 0}), spk::Exception);
	EXPECT_EQ(generator.activeChunkCount(), 1u);
	release.set_value();
	const auto a = first.get();
	ASSERT_TRUE(a);
	EXPECT_EQ(generator.activeChunkCount(), 0u);
	const auto b = generator.generate({0, 0, 0});
	ASSERT_TRUE(b);
	EXPECT_EQ(idAt(*a, 0, 15, 0), idAt(*b, 0, 15, 0));
	EXPECT_EQ(generator.samples.load(), 289);
	EXPECT_EQ(generator.activeChunkCount(), 0u);
}

TEST(VoxelStratumInstanceTest, ResolvesAbsoluteHeightsAndVoxelIDs)
{
	using Grid = spk::World::Voxel::Strata::Grid;
	Biome biome;
	auto instanceGrid = Grid::obtain({1, 1});
	instanceGrid->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, 17.75);
	const auto *instance = instanceGrid->at({0, 0}).get();
	EXPECT_EQ(instance->voxelIDAt(18), 0u);
	EXPECT_EQ(instance->voxelIDAt(17), 1u);
	EXPECT_EQ(instance->voxelIDAt(16), 2u);
	EXPECT_EQ(instance->voxelIDAt(15), 2u);
	EXPECT_EQ(instance->voxelIDAt(14), 3u);
	EXPECT_EQ(instance->voxelIDAt(-200), 3u);
	// Resolving a profile does not require the world's registry.
	biome.strata().front().materials = {{5, 1}};
	auto unregisteredGrid = Grid::obtain({1, 1});
	unregisteredGrid->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, 17.75);
	const auto *unregistered = unregisteredGrid->at({0, 0}).get();
	EXPECT_EQ(unregistered->voxelIDAt(17), 5u);
	biome.strata().front().materials = {{1, 1}};
	EXPECT_THROW((void)instance->voxelIDAt(std::numeric_limits<double>::infinity()), spk::Exception);

	biome.strata().resize(2);
	auto finiteGrid = Grid::obtain({1, 1});
	finiteGrid->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, -2.25);
	const auto *finite = finiteGrid->at({0, 0}).get();
	EXPECT_EQ(finite->voxelIDAt(-2), 0u);
	EXPECT_EQ(finite->voxelIDAt(-3), 1u);
	EXPECT_EQ(finite->voxelIDAt(-4), 2u);
	EXPECT_EQ(finite->voxelIDAt(-5), 2u);
	EXPECT_EQ(finite->voxelIDAt(-6), 0u);

	biome.strata().clear();
	auto emptyGrid = Grid::obtain({1, 1});
	emptyGrid->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, 0);
	const auto *empty = emptyGrid->at({0, 0}).get();
	EXPECT_EQ(empty->voxelIDAt(0), 0u);
	EXPECT_EQ(empty->voxelIDAt(-100), 0u);
}

TEST(VoxelStratumInstanceTest, ReusesGridAndInstancesWithoutKeepingOldLayers)
{
	using Grid = spk::World::Voxel::Strata::Grid;
	Biome biome;
	auto grid = Grid::obtain({2, 1});
	grid->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, 17);
	grid->resolve(spk::Vector2UInt{1, 0}, biome, {1, 0}, 29);
	const auto *gridAddress = grid.get();
	const auto *first = (*grid)[{0, 0}].get();
	const auto *second = (*grid)[{1, 0}].get();
	EXPECT_NE(first, second);
	grid = {};

	auto recycled = Grid::obtain({2, 1});
	EXPECT_EQ(recycled.get(), gridAddress);
	EXPECT_FALSE(static_cast<bool>((*recycled)[{0, 0}]));
	EXPECT_FALSE(static_cast<bool>((*recycled)[{1, 0}]));
	biome.strata().back().thickness = Biome::Stratum::Thickness::Fixed{2};
	recycled->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, -10);
	recycled->resolve(spk::Vector2UInt{1, 0}, biome, {1, 0}, 40);
	const auto *a = (*recycled)[{0, 0}].get();
	const auto *b = (*recycled)[{1, 0}].get();
	EXPECT_TRUE((a == first && b == second) || (a == second && b == first));
	EXPECT_EQ(a->voxelIDAt(-10), 1u);
	EXPECT_EQ(a->voxelIDAt(-100), 0u);
	EXPECT_EQ(b->voxelIDAt(40), 1u);
	EXPECT_EQ(b->voxelIDAt(17), 0u);
}

TEST(VoxelStratumInstanceTest, FailedResolutionReturnsInstanceAndClearsPartialLayers)
{
	using Grid = spk::World::Voxel::Strata::Grid;
	Biome biome;
	auto initial = Grid::obtain({1, 1});
	initial->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, 0);
	const auto *address = initial.get();
	initial = {};
	biome.strata()[1].materials.clear();
	auto recovered = Grid::obtain({1, 1});
	EXPECT_EQ(recovered.get(), address);
	EXPECT_THROW(recovered->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, 50), spk::Exception);
	EXPECT_FALSE(static_cast<bool>(recovered->at({0, 0})));
	biome.strata()[1].materials = {{2, 1}};
	recovered->resolve(spk::Vector2UInt{0, 0}, biome, {0, 0}, -1);
	const auto *profile = recovered->at({0, 0}).get();
	ASSERT_NE(profile, nullptr);
	EXPECT_EQ(profile->voxelIDAt(50), 0u);
	EXPECT_EQ(profile->voxelIDAt(-1), 1u);
	EXPECT_EQ(profile->voxelIDAt(-2), 2u);
	EXPECT_EQ(profile->voxelIDAt(-4), 3u);
}

TEST(VoxelBiomeGeneratorTest, StrataUseFinalHeightMapAfterSurfaceEdits)
{
	class RaiseSurface : public Generator::SurfacePass
	{
	protected:
		std::uint64_t mask() const override
		{
			return 16;
		}
		std::uint64_t dependencyMask() const override
		{
			return 2;
		}
		spk::Task<void>::Routine _applyColumn(const spk::Vector2Int &coordinate, Context &context) override
		{
			auto &data = context.data();
			auto &grid = *data.column(coordinate).heights;
			const auto size = grid.sampleSize();
			for (std::uint32_t z = 0; z < size.y; ++z)
			{
				for (std::uint32_t x = 0; x < size.x; ++x)
				{
					grid.sample({x, z}) += 16.0f;
				}
			}
			co_return;
		}
	};

	class EditedGenerator : public Generator
	{
	public:
		EditedGenerator()
		{
			insertPass<RaiseSurface>(2);
		}
	};

	EditedGenerator generator;
	const auto lower = generator.generate({-1, 1, 0});
	const auto upper = generator.generate({-1, 2, 0});
	ASSERT_TRUE(lower && upper);
	EXPECT_EQ(idAt(*lower, 0, 15, 0), 2u);
	EXPECT_EQ(idAt(*upper, 0, 0, 0), 2u);
	EXPECT_EQ(idAt(*upper, 0, 1, 0), 1u);
	EXPECT_EQ(idAt(*upper, 0, 2, 0), 0u);
}

namespace
{
	using Scenery = spk::World::Voxel::PrefabDistribution;
	using Asset = spk::Voxel::Prefab;
	using Orientation = spk::Voxel::Shape::HorizontalOrientation;
	using Coordinate = spk::World::ChunkCoordinate;

	std::map<unsigned, Asset> sceneryAssets()
	{
		std::map<unsigned, Asset> assets;
		for (unsigned id : {3u, 4u})
		{
			spk::Voxel::Volume::Builder volume({23, 19, 3});
			for (unsigned x = 0; x < 23; ++x)
			{
				volume.set({x, 0, 1}, id, Orientation::ZNegative);
			}
			for (unsigned y = 0; y < 19; ++y)
			{
				volume.set({1, y, 1}, id, Orientation::ZPositive, spk::Voxel::Shape::VerticalOrientation::YNegative);
			}
			Asset::Builder prefab(volume.build());
			prefab.setAnchor({2, 1, -1});
			assets.emplace(id, prefab.build());
		}
		return assets;
	}
	void configureScenery(Generator &generator, std::uint64_t seed)
	{
		generator.configurePrefabs(seed);
		generator.addPass<Generator::PrefabDistributionPass>();
		generator.addPass<Generator::PrefabNeighborhoodPass>();
		generator.addPass<Generator::PrefabApplicationPass>();
	}
	std::vector<std::uint32_t> words(const Chunk &chunk)
	{
		std::vector<std::uint32_t> result;
		for (unsigned z = 0; z < 16; ++z)
		{
			for (unsigned y = 0; y < 16; ++y)
			{
				for (unsigned x = 0; x < 16; ++x)
				{
					result.push_back(chunk.volume().atRaw({x, y, z}));
				}
			}
		}
		return result;
	}

	TEST(PrefabWorldTest, CompletePackedWorldSurvivesSchedulingRegenerationAndFlush)
	{
		const auto assets = sceneryAssets();
		Scenery::Rule rule{.id = 74, .choices = {{assets.at(3), 1}, {assets.at(4), 2}}, .spacing = {9, 12}, .jitter = {4, 3}, .offset = {-2, 1}, .probability = 0.8};
		rule.consultation = {1, 0};
		rule.suitability = [](auto position, const auto &sample) {
			return sample({-1, 0}) == position.y ? 1.0 : 0.0;
		};
		std::vector<Coordinate> order{{-1, 1, -1}, {0, 1, 0}, {-1, 2, -1}, {0, 2, 0}, {1, 1, 0}, {1, 2, 0}};
		Generator reference(1.0f, Biome().strata(), {rule});
		configureScenery(reference, 51);
		std::map<Coordinate, std::vector<std::uint32_t>> expected;
		for (auto c : order)
		{
			expected[c] = words(*reference.generate(c));
		}
		ASSERT_TRUE(std::ranges::any_of(expected.at({0, 2, 0}), [](auto word) {
			return word != 0;
		}));
		for (int mode = 0; mode < 3; ++mode)
		{
			Generator world(1.0f, Biome().strata(), {rule});
			configureScenery(world, 51);
			if (mode == 0)
			{
				std::ranges::reverse(order);
			}
			if (mode == 1)
			{
				std::shuffle(order.begin(), order.end(), std::mt19937(9));
			}
			if (mode == 2)
			{
				std::vector<std::future<void>> jobs;
				for (auto c : order)
				{
					jobs.push_back(std::async(std::launch::async, [&, c] {
						EXPECT_EQ(words(*world.generate(c)), expected.at(c));
					}));
				}
				for (auto &job : jobs)
				{
					job.get();
				}
			}
			else
			{
				for (auto c : order)
				{
					EXPECT_EQ(words(*world.generate(c)), expected.at(c));
				}
			}
			const auto samples = world.samples.load();
			EXPECT_EQ(words(*world.generate(order.front())), expected.at(order.front()));
			EXPECT_EQ(world.samples.load(), samples);
			world.flush();
			EXPECT_EQ(words(*world.generate(order.back())), expected.at(order.back()));
		}
	}

	TEST(PrefabWorldTest, SingleObservedChunkReceivesOffRegionStructureAndRetriesFailedDistribution)
	{
		const auto assets = sceneryAssets();
		Scenery::Rule rule{.id = 1, .choices = {{assets.at(4), 1}}, .spacing = {128, 128}, .rotations = {Orientation::XPositive}};
		std::atomic_bool fail = true;
		rule.suitability = [&](auto, const auto &) {
			if (fail.exchange(false))
			{
				throw spk::Exception("once");
			}
			return 1.0;
		};
		Generator world(1.0f, Biome().strata(), {rule});
		configureScenery(world, 5);
		const Coordinate only{1, 1, 0};
		EXPECT_THROW((void)world.generate(only), spk::Exception);
		EXPECT_EQ(world.activeChunkCount(), 0u);
		const auto chunk = world.generate(only);
		ASSERT_TRUE(chunk);
		EXPECT_EQ(chunk->volume().idAt({0, 1, 2}), 4u);
		const auto again = world.generate(only);
		EXPECT_EQ(words(*chunk), words(*again));
	}

	TEST(PrefabWorldTest, AbsenceOfSolidStrataSuppressesSurfacePlacement)
	{
		const auto assets = sceneryAssets();
		Generator world(1.0f, {}, {{.id = 1, .choices = {{assets.at(4), 1}}, .spacing = {7, 7}}});
		configureScenery(world, 0);
		EXPECT_TRUE(std::ranges::all_of(words(*world.generate({0, 1, 0})), [](auto word) {
			return word == 0;
		}));
	}
}
