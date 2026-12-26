#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../../../../tests/common/voxel/biome_showcase_generation.hpp"
#include "core/threading/worker_pool.hpp"

namespace
{
	namespace showcase = sparkle_test::biome_showcase;
	using Coordinate = showcase::terrain::Coordinate;
	using Chunk = showcase::terrain::Chunk;
	using Clock = std::chrono::steady_clock;
	using Generator = showcase::Generator;

	constexpr double TargetMilliseconds = 1.0;
	constexpr std::size_t CacheSamples = 50;

	struct VolumeSample
	{
		std::array<spk::Voxel::Volume::PackedCell::Storage, 4096> cells{};
		std::size_t prefabVoxels = 0;

		bool operator==(const VolumeSample &) const = default;
	};

	VolumeSample sample(const Chunk &chunk)
	{
		VolumeSample result;
		std::size_t index = 0;
		for (unsigned z = 0; z < 16; ++z)
		{
			for (unsigned y = 0; y < 16; ++y)
			{
				for (unsigned x = 0; x < 16; ++x)
				{
					const auto raw = chunk.volume().atRaw({x, y, z});
					result.cells[index++] = raw;
					result.prefabVoxels += spk::Voxel::Volume::PackedCell::definitionId(raw) > showcase::Snow;
				}
			}
		}
		return result;
	}

	template <typename T>
	std::string rawSamples(const std::vector<T> &samples)
	{
		std::ostringstream stream;
		stream << std::fixed << std::setprecision(9);
		for (std::size_t i = 0; i < samples.size(); ++i)
		{
			if (i != 0)
			{
				stream << ',';
			}
			stream << samples[i];
		}
		return stream.str();
	}

	void report(const std::string &name, std::vector<double> timings, bool budget = false)
	{
		ASSERT_FALSE(timings.empty());
		::testing::Test::RecordProperty(name + "_raw_ms", rawSamples(timings));
		std::sort(timings.begin(), timings.end());
		const double median = (timings[(timings.size() - 1) / 2] + timings[timings.size() / 2]) / 2.0;
		const double minimum = timings.front();
		const double p99 = timings[(timings.size() * 99 + 99) / 100 - 1];
		const double p95 = timings[(timings.size() * 95 + 99) / 100 - 1];
		const double maximum = timings.back();
		const double total = std::accumulate(timings.begin(), timings.end(), 0.0);
		const double mean = total / timings.size();
		double variance = 0.0;
		for (const double value : timings)
		{
			variance += (value - mean) * (value - mean);
		}
		const double deviation = std::sqrt(variance / timings.size());
		const auto overBudget = std::count_if(timings.begin(), timings.end(), [](double duration) {
			return duration > TargetMilliseconds;
		});
		std::cout << std::fixed << std::setprecision(3)
				  << "[Generation] " << name << " | samples=" << timings.size()
				  << " | min=" << minimum << " ms | mean=" << mean << " ms | median=" << median << " ms | stddev=" << deviation
				  << " ms | p95=" << p95 << " ms | p99=" << p99 << " ms | total=" << total << " ms | max=" << maximum << " ms";
		if (budget)
		{
			std::cout << " | over 1 ms=" << overBudget;
			::testing::Test::RecordProperty(name + "_over_budget", std::to_string(overBudget));
		}
		std::cout << '\n';
		::testing::Test::RecordProperty(name + "_samples", std::to_string(timings.size()));
		::testing::Test::RecordProperty(name + "_min_ms", std::to_string(minimum));
		::testing::Test::RecordProperty(name + "_stddev_ms", std::to_string(deviation));
		::testing::Test::RecordProperty(name + "_p99_ms", std::to_string(p99));
		::testing::Test::RecordProperty(name + "_total_ms", std::to_string(total));
		::testing::Test::RecordProperty(name + "_mean_ms", std::to_string(mean));
		::testing::Test::RecordProperty(name + "_median_ms", std::to_string(median));
		::testing::Test::RecordProperty(name + "_p95_ms", std::to_string(p95));
		::testing::Test::RecordProperty(name + "_max_ms", std::to_string(maximum));
	}

	using PassTimings = std::map<std::string, std::vector<double>>;

	void collectPassTimings(
		PassTimings &timings,
		const spk::Profiler::TimeMeasurementSummaries &before,
		const spk::Profiler::TimeMeasurementSummaries &after,
		std::size_t sampleIndex)
	{
		for (const auto &[name, summary] : after)
		{
			if (name == Generator::GenerationMeasurement)
			{
				continue;
			}
			const auto previous = before.find(name);
			const auto total = previous == before.end() ? spk::Chronometer::Duration{} : previous->second.total;
			auto &samples = timings[name];
			samples.resize(sampleIndex, 0.0);
			samples.push_back(std::chrono::duration<double, std::milli>(summary.total - total).count());
		}
	}

	using Summaries = spk::Profiler::TimeMeasurementSummaries;

	struct Series
	{
		std::vector<double> latency;
		std::vector<Coordinate> coordinates;
		PassTimings passes;
		std::map<std::string, std::vector<std::size_t>> executions;
	};

	spk::Profiler::TimeMeasurement::Summary lookup(const Summaries &summaries, const std::string &name)
	{
		const auto found = summaries.find(name);
		return found == summaries.end() ? spk::Profiler::TimeMeasurement::Summary{} : found->second;
	}

	std::size_t invocations(const Summaries &before, const Summaries &after, const std::string &name)
	{
		return lookup(after, name).nbSample - lookup(before, name).nbSample;
	}

	template <typename TGenerator>
	void capture(Series &series, TGenerator &generator, const Coordinate &coordinate, bool cold, bool prefabs, VolumeSample &output)
	{
		const auto before = generator.profiler().timeMeasurementSummaries();
		const auto start = Clock::now();
		const auto chunk = generator.generate(coordinate);
		const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
		const auto after = generator.profiler().timeMeasurementSummaries();
		ASSERT_TRUE(chunk);
		const auto index = series.latency.size();
		series.latency.push_back(elapsed);
		series.coordinates.push_back(coordinate);
		for (const auto &[name, summary] : after)
		{
			const auto previous = lookup(before, name);
			ASSERT_GE(summary.nbSample, previous.nbSample);
			ASSERT_GE(summary.total, previous.total);
			auto &samples = series.passes[name];
			samples.resize(index, 0.0);
			samples.push_back(std::chrono::duration<double, std::milli>(summary.total - previous.total).count());
			auto &counts = series.executions[name];
			counts.resize(index, 0u);
			counts.push_back(summary.nbSample - previous.nbSample);
		}
		EXPECT_EQ(invocations(before, after, Generator::GenerationMeasurement), 1u);
		for (const auto *name : {"Biome distribution", "Height combination", "Strata generation"})
		{
			if (cold)
			{
				EXPECT_GT(invocations(before, after, name), 0u);
			}
			else
			{
				EXPECT_EQ(invocations(before, after, name), 0u);
			}
		}
		for (const auto *name : {"Prepare chunk", "Strata application", "Build chunk"})
		{
			EXPECT_EQ(invocations(before, after, name), 1u);
		}
		if (prefabs)
		{
			EXPECT_EQ(invocations(before, after, "Prefab application"), 1u);
			for (const auto *name : {"Prefab distribution", "Prefab neighborhood"})
			{
				if (cold)
				{
					EXPECT_GT(invocations(before, after, name), 0u);
				}
				else
				{
					EXPECT_EQ(invocations(before, after, name), 0u);
				}
			}
		}
		output = sample(*chunk);
	}

	void reportSeries(const std::string &name, Series &series)
	{
		ASSERT_EQ(series.latency.size(), CacheSamples);
		const auto worst = std::max_element(series.latency.begin(), series.latency.end());
		const auto &coordinate = series.coordinates[static_cast<std::size_t>(worst - series.latency.begin())];
		std::cout << "[Generation worst] " << name << " | seed=" << showcase::terrain::Seed
				  << " | coordinate=" << coordinate.x << ',' << coordinate.y << ',' << coordinate.z << " | ms=" << *worst << '\n';
		::testing::Test::RecordProperty(name + "_worst_coordinate", std::to_string(coordinate.x) + "," + std::to_string(coordinate.y) + "," + std::to_string(coordinate.z));
		std::ostringstream locations;
		for (const auto &location : series.coordinates)
		{
			locations << location.x << ',' << location.y << ',' << location.z << ';';
		}
		::testing::Test::RecordProperty(name + "_coordinates", locations.str());
		::testing::Test::RecordProperty(name + "_seed", std::to_string(showcase::terrain::Seed));
		report(name, series.latency, true);
		for (auto &[pass, samples] : series.passes)
		{
			samples.resize(CacheSamples, 0.0);
			auto key = pass;
			std::replace(key.begin(), key.end(), ' ', '_');
			std::replace(key.begin(), key.end(), '/', '_');
			auto &counts = series.executions.at(pass);
			counts.resize(CacheSamples, 0u);
			const auto count = std::accumulate(counts.begin(), counts.end(), std::size_t{0});
			const auto total = std::accumulate(samples.begin(), samples.end(), 0.0);
			const bool global = pass == Generator::GenerationMeasurement;
			const std::string prefix = global ? name + "_generator_latency" : name + "_pass_" + key;
			const auto worstPass = std::max_element(samples.begin(), samples.end());
			const auto &worstCoordinate = series.coordinates[static_cast<std::size_t>(worstPass - samples.begin())];
			::testing::Test::RecordProperty(prefix + "_worst_coordinate", std::to_string(worstCoordinate.x) + "," + std::to_string(worstCoordinate.y) + "," + std::to_string(worstCoordinate.z));
			::testing::Test::RecordProperty(prefix + "_raw_execution_counts", rawSamples(counts));
			::testing::Test::RecordProperty(prefix + "_min_executions_per_request", std::to_string(*std::min_element(counts.begin(), counts.end())));
			::testing::Test::RecordProperty(prefix + "_max_executions_per_request", std::to_string(*std::max_element(counts.begin(), counts.end())));
			::testing::Test::RecordProperty(prefix + "_executions", std::to_string(count));
			::testing::Test::RecordProperty(prefix + "_mean_ms_per_execution", std::to_string(count == 0 ? 0.0 : total / count));
			std::cout << "[Generation executions] " << prefix << " | count=" << count
					  << " | mean ms/execution=" << (count == 0 ? 0.0 : total / count)
					  << " | min/max executions per request=" << *std::min_element(counts.begin(), counts.end()) << '/' << *std::max_element(counts.begin(), counts.end())
					  << " | worst coordinate=" << worstCoordinate.x << ',' << worstCoordinate.y << ',' << worstCoordinate.z << '\n';
			report(prefix, std::move(samples), global);
		}
	}

	void measureLandscape(showcase::Landscape type, bool prefabs, int maximumY)
	{
		const auto definitions = showcase::registry();
		Generator generator(definitions, type, Generator::Settings{.prefabs = prefabs});
		Series cold, warmColumn, regenerated;
		std::size_t prefabVoxels = 0;
		for (std::size_t i = 0; i < CacheSamples; ++i)
		{
			const Coordinate coordinate{static_cast<int>(i % 10) - 5, static_cast<int>(i % static_cast<std::size_t>(maximumY + 1)), static_cast<int>(i / 10) - 2};
			SCOPED_TRACE(i);
			generator.flush();
			VolumeSample expected;
			capture(cold, generator, coordinate, true, prefabs, expected);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			prefabVoxels += expected.prefabVoxels;

			// Prime only the column, never the measured chunk. Setup is outside the timer.
			generator.flush();
			ASSERT_TRUE(generator.generate({coordinate.x, coordinate.y + 1, coordinate.z}));
			VolumeSample actual;
			capture(warmColumn, generator, coordinate, false, prefabs, actual);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			EXPECT_TRUE(actual == expected);

			// Same coordinate as the previous measured request, with no flush.
			capture(regenerated, generator, coordinate, false, prefabs, actual);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			EXPECT_TRUE(actual == expected);
		}
		if (!prefabs)
		{
			EXPECT_EQ(prefabVoxels, 0u);
		}
		else if (type == showcase::Landscape::Plains || type == showcase::Landscape::Canyon || type == showcase::Landscape::Peaks || type == showcase::Landscape::Mixed || type == showcase::Landscape::Volcano)
		{
			EXPECT_GT(prefabVoxels, 0u);
		}
		::testing::Test::RecordProperty("prefab_voxels", std::to_string(prefabVoxels));
		reportSeries("cold", cold);
		reportSeries("warm_column", warmColumn);
		reportSeries("regenerated", regenerated);
	}

	void measureStone(bool neighbor)
	{
		const auto definitions = showcase::registry();
		const spk::Vector2Int source{neighbor ? 1 : 0, 0};
		const showcase::Distribution::Rule rule{
			.id = 1,
			.choices = {{showcase::stone(5, showcase::Pebble), 1}},
			.spacing = {16, 16},
			.offset = {neighbor ? 0 : 8, 8},
			.probability = 1,
			.rotations = {showcase::Distribution::Orientation::XPositive}};
		Generator generator(definitions, showcase::Landscape::Plains, Generator::Settings{.region = showcase::Distribution::Region{source, source}, .rule = rule});
		const Coordinate coordinate{0, 0, 0};
		// The bounded fixture deliberately uses the same coordinate, to preserve
		// the local/external source guarantee over all fifty repetitions.
		Series cold, warmColumn, regenerated;
		for (std::size_t i = 0; i < CacheSamples; ++i)
		{
			SCOPED_TRACE(i);
			generator.flush();
			VolumeSample expected, actual;
			capture(cold, generator, coordinate, true, true, expected);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			EXPECT_GT(expected.prefabVoxels, 0u);
			generator.flush();
			ASSERT_TRUE(generator.generate({0, 1, 0}));
			capture(warmColumn, generator, coordinate, false, true, actual);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			EXPECT_TRUE(actual == expected);
			capture(regenerated, generator, coordinate, false, true, actual);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			EXPECT_TRUE(actual == expected);
		}
		reportSeries("cold", cold);
		reportSeries("warm_column", warmColumn);
		reportSeries("regenerated", regenerated);
	}
}

TEST(VoxelGenerationBenchmark, PlainsTerrainOnly)
{
	measureLandscape(showcase::Landscape::Plains, false, 0);
}

TEST(VoxelGenerationBenchmark, PlainsLocalPrefab)
{
	measureStone(false);
}

TEST(VoxelGenerationBenchmark, PlainsExternalPrefab)
{
	measureStone(true);
}

TEST(VoxelGenerationBenchmark, PlainsStandardScenery)
{
	measureLandscape(showcase::Landscape::Plains, true, 1);
}

TEST(VoxelGenerationBenchmark, CanyonStandardScenery)
{
	measureLandscape(showcase::Landscape::Canyon, true, 3);
}

TEST(VoxelGenerationBenchmark, PeaksStandardScenery)
{
	measureLandscape(showcase::Landscape::Peaks, true, 4);
}

TEST(VoxelGenerationBenchmark, MixedStandardScenery)
{
	measureLandscape(showcase::Landscape::Mixed, true, 4);
}

TEST(VoxelGenerationBenchmark, VolcanoStandardScenery)
{
	measureLandscape(showcase::Landscape::Volcano, true, 4);
}

TEST(VoxelGenerationBenchmark, CanyonTerrainOnly)
{
	measureLandscape(showcase::Landscape::Canyon, false, 3);
}

TEST(VoxelGenerationBenchmark, PeaksTerrainOnly)
{
	measureLandscape(showcase::Landscape::Peaks, false, 4);
}

TEST(VoxelGenerationBenchmark, MixedTerrainOnly)
{
	measureLandscape(showcase::Landscape::Mixed, false, 4);
}

TEST(VoxelGenerationBenchmark, VolcanoTerrainOnly)
{
	measureLandscape(showcase::Landscape::Volcano, false, 4);
}

TEST(VoxelGenerationBenchmark, SeaTerrainOnly)
{
	measureLandscape(showcase::Landscape::Sea, false, 0);
}

TEST(VoxelGenerationBenchmark, CliffsTerrainOnly)
{
	measureLandscape(showcase::Landscape::Cliffs, false, 3);
}

TEST(VoxelGenerationBenchmark, CoastTerrainOnly)
{
	measureLandscape(showcase::Landscape::Coast, false, 3);
}

TEST(VoxelGenerationBenchmark, TerracesTerrainOnly)
{
	measureLandscape(showcase::Landscape::Terraces, false, 2);
}

TEST(VoxelGenerationBenchmark, DunesTerrainOnly)
{
	measureLandscape(showcase::Landscape::Dunes, false, 1);
}

TEST(VoxelGenerationBenchmark, SeaStandardScenery)
{
	measureLandscape(showcase::Landscape::Sea, true, 0);
}

TEST(VoxelGenerationBenchmark, CliffsStandardScenery)
{
	measureLandscape(showcase::Landscape::Cliffs, true, 3);
}

TEST(VoxelGenerationBenchmark, CoastStandardScenery)
{
	measureLandscape(showcase::Landscape::Coast, true, 3);
}

TEST(VoxelGenerationBenchmark, TerracesStandardScenery)
{
	measureLandscape(showcase::Landscape::Terraces, true, 2);
}

TEST(VoxelGenerationBenchmark, DunesStandardScenery)
{
	measureLandscape(showcase::Landscape::Dunes, true, 1);
}

TEST(VoxelGenerationBenchmark, ParallelWorkerScaling)
{
	const auto definitions = showcase::registry();
	Generator generator(definitions, showcase::Landscape::Mixed);
	std::vector<Coordinate> coordinates;
	for (int x = -2; x < 2; ++x)
	{
		for (int z = -2; z < 2; ++z)
		{
			for (int y = 0; y < 3; ++y)
			{
				coordinates.push_back({x, y, z});
			}
		}
	}
	std::vector<VolumeSample> reference;
	const auto available = std::max(1u, std::thread::hardware_concurrency());
	double baseline = 0;
	for (const auto count : {1u, 2u, 4u, 8u, 16u})
	{
		if (count > available)
		{
			continue;
		}
		spk::WorkerPool pool(count);
		std::vector<double> timings;
		PassTimings passTimings;
		for (std::size_t repeat = 0; repeat < CacheSamples; ++repeat)
		{
			generator.flush();
			std::vector<spk::Task<std::optional<Chunk>>::Answer> answers;
			answers.reserve(coordinates.size());
			const auto before = generator.profiler().timeMeasurementSummaries();
			const auto start = Clock::now();
			for (const auto &coordinate : coordinates)
			{
				answers.push_back(generator.generateAsync(pool, coordinate));
			}
			for (const auto &answer : answers)
			{
				answer.wait();
			}
			timings.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
			collectPassTimings(passTimings, before, generator.profiler().timeMeasurementSummaries(), timings.size() - 1);
			for (std::size_t i = 0; i < answers.size(); ++i)
			{
				const auto &result = answers[i].get();
				ASSERT_TRUE(result);
				if (count == 1 && repeat == 0)
				{
					reference.push_back(sample(*result));
				}
				else
				{
					EXPECT_TRUE(sample(*result) == reference[i]);
				}
			}
		}
		const auto mean = std::accumulate(timings.begin(), timings.end(), 0.0) / timings.size();
		const auto prefix = "parallel_workers_" + std::to_string(count);
		report(prefix + "_batch", timings);
		for (const auto &[name, samples] : passTimings)
		{
			const auto work = std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size();
			std::cout << "[WorkerScaling] workers=" << count << " | pass=" << name << " | accumulated active=" << work << " ms/batch\n";
			auto key = name;
			std::replace(key.begin(), key.end(), ' ', '_');
			report(prefix + "_pass_" + key, samples);
		}
		if (count == 1)
		{
			baseline = mean;
		}
		std::cout << "[WorkerScaling] workers=" << count << " | chunks=" << coordinates.size()
				  << " | batch=" << mean << " ms | chunks/s=" << coordinates.size() * 1000.0 / mean
				  << " | speedup=" << baseline / mean << " | efficiency=" << baseline / (mean * count) << '\n';
	}
}

namespace
{
	constexpr std::size_t MicroSamples = 50;
	constexpr std::size_t Points = 256;
	using Strata = spk::World::Voxel::Strata;
	using Biome = spk::World::Voxel::Biome;
	using Influence = spk::World::SurfaceBiome::Influence;

	spk::Vector2 point(std::size_t i)
	{
		return {static_cast<float>(i % 16), static_cast<float>(i / 16)};
	}

	template <typename F>
	void micro(const std::string &name, std::size_t operations, F operation)
	{
		std::vector<double> timings;
		double reference = 0.0;
		for (std::size_t repeat = 0; repeat <= MicroSamples; ++repeat)
		{
			double checksum = 0.0;
			const auto start = Clock::now();
			for (std::size_t i = 0; i < operations; ++i)
			{
				checksum += operation(i);
			}
			const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			ASSERT_TRUE(std::isfinite(checksum));
			if (repeat == 0)
			{
				reference = checksum;
			}
			else
			{
				EXPECT_EQ(checksum, reference);
				timings.push_back(elapsed);
			}
		}
		const auto total = std::accumulate(timings.begin(), timings.end(), 0.0);
		const double nsPerOperation = total * 1000000.0 / (operations * timings.size());
		::testing::Test::RecordProperty(name + "_operations_per_batch", std::to_string(operations));
		::testing::Test::RecordProperty(name + "_mean_ns_per_operation", std::to_string(nsPerOperation));
		::testing::Test::RecordProperty(name + "_checksum", std::to_string(reference));
		std::cout << "[Generation micro] " << name << " | operations/batch=" << operations
				  << " | mean ns/operation=" << nsPerOperation << " | checksum=" << reference << '\n';
		report(name, std::move(timings));
	}

	class FlatBiome final : public Biome
	{
	public:
		float groundHeight(const spk::Vector2 &) const override
		{
			return 17.75f;
		}
	};

	void configureLayers(Biome &biome, bool weighted, bool noise, bool variable)
	{
		Biome::Stratum layer;
		layer.materials = {{showcase::Grass, 1}};
		if (weighted)
		{
			layer.materials.push_back({showcase::Soil, 2});
		}
		if (noise)
		{
			layer.distribution = Biome::Stratum::Distribution::Perlin{};
		}
		if (variable)
		{
			layer.thickness = Biome::Stratum::Thickness::Variable{1, 5};
		}
		biome.strata().push_back(layer);
		layer.thickness = Biome::Stratum::Thickness::Fixed{2};
		biome.strata().push_back(layer);
		layer.thickness = Biome::Stratum::Thickness::Infinite{};
		biome.strata().push_back(layer);
	}

	void measureLayers(const std::string &name, Biome &biome)
	{
		micro(name, Points, [&](std::size_t i) {
			double checksum = 0.0;
			biome.sampleStrata(point(i), [&](const Biome::Layer &layer) {
				checksum += layer.voxelID + layer.thickness.value_or(0);
			});
			return checksum;
		});
	}

	template <typename F>
	void gridPoints(const std::string &name, F operation)
	{
		micro(name, Points, [&](std::size_t i) {
			return operation(point(i));
		});
	}

	void measureRecipe(const std::string &name, showcase::Landscape landscape)
	{
		const showcase::LandscapeBiome biome(landscape, false);
		micro(name, 289, [&](std::size_t i) {
			return biome.groundHeight({static_cast<float>(i % 17) - 8.0f, static_cast<float>(i / 17) - 8.0f});
		});
	}
}

TEST(VoxelGenerationBenchmark, PerlinOctavesAndDimensions)
{
	for (const int octaves : {1, 2, 4, 8})
	{
		spk::Perlin noise(showcase::terrain::Seed);
		noise.setOctaves(octaves);
		noise.setFrequency(0.045f);
		const auto prefix = "perlin_" + std::to_string(octaves);
		micro(prefix + "_1d", 4096, [&](std::size_t i) {
			return noise.sample1D(static_cast<float>(i) * 0.137f - 123.0f);
		});
		micro(prefix + "_2d", 4096, [&](std::size_t i) {
			const auto x = static_cast<float>(i) * 0.137f - 123.0f;
			return noise.sample2D(x, x * 0.61f);
		});
		micro(prefix + "_3d", 4096, [&](std::size_t i) {
			const auto x = static_cast<float>(i) * 0.137f - 123.0f;
			return noise.sample3D(x, x * 0.61f, -x * 0.29f);
		});
	}
}

TEST(VoxelGenerationBenchmark, PerlinGridAndLargeCoordinates)
{
	spk::Perlin noise(showcase::terrain::Seed);
	noise.setOctaves(1);
	for (const auto offset : {0.0f, -1024.0f, 1000000.0f, -1000000.0f, 1.0e12f})
	{
		gridPoints("noise_grid_" + std::to_string(offset), [&](const spk::Vector2 &p) {
			return noise.sample2D((p.x + offset) * 0.045f, (p.y - offset) * 0.045f);
		});
	}
}

TEST(VoxelGenerationBenchmark, HeightRecipeCosts)
{
	measureRecipe("height_plains", showcase::Landscape::Plains);
	measureRecipe("height_canyon", showcase::Landscape::Canyon);
	measureRecipe("height_peaks", showcase::Landscape::Peaks);
	measureRecipe("height_sea", showcase::Landscape::Sea);
	measureRecipe("height_cliffs", showcase::Landscape::Cliffs);
	measureRecipe("height_terraces", showcase::Landscape::Terraces);
	measureRecipe("height_dunes", showcase::Landscape::Dunes);
	measureRecipe("height_volcano", showcase::Landscape::Volcano);
}

TEST(VoxelGenerationBenchmark, HeightGridSampling)
{
	auto grid = spk::World::HeightMap::Grid::obtain({{16, 16}, 1.0f}, {});
	for (unsigned z = 0; z <= 16; ++z)
	{
		for (unsigned x = 0; x <= 16; ++x)
		{
			grid->sample({x, z}) = static_cast<float>(x + 2 * z);
		}
	}
	EXPECT_FLOAT_EQ(grid->interpolate({4.25f, 5.5f}), 15.25f);
	micro("height_direct", Points, [&](std::size_t i) {
		return grid->sample({static_cast<unsigned>(i % 16), static_cast<unsigned>(i / 16)});
	});
	gridPoints("height_aligned", [&](const spk::Vector2 &p) {
		return grid->interpolate(p);
	});
	gridPoints("height_fractional", [&](const spk::Vector2 &p) {
		return grid->interpolate(p + spk::Vector2{0.25f, 0.5f});
	});
}

TEST(VoxelGenerationBenchmark, InfluenceNormalizationAndSelection)
{
	FlatBiome first, second, third, fourth;
	using Cell = Influence::Cell<4>;
	micro("influence_single", Points, [&](std::size_t i) {
		Cell cell{};
		cell[0] = {&first, static_cast<float>(i + 1)};
		cell.normalize();
		return cell[0].weight;
	});
	micro("influence_four", Points, [&](std::size_t i) {
		Cell cell{};
		cell[0] = {&first, static_cast<float>(i + 1)};
		cell[1] = {&second, 2};
		cell[2] = {&third, 3};
		cell[3] = {&fourth, 4};
		cell.normalize();
		return cell[0].weight + 2.0 * cell[1].weight + 3.0 * cell[2].weight + 4.0 * cell[3].weight;
	});
	Cell cell{};
	cell[0] = {&first, 1};
	cell[1] = {&second, 2};
	cell.normalize();
	EXPECT_EQ(cell.dominant(), &second);
}

TEST(VoxelGenerationBenchmark, InfluenceGridSampling)
{
	FlatBiome first, second;
	using Grid = Influence::Grid<4>;
	auto grid = Grid::obtain({{16, 16}, 1.0f}, {});
	for (unsigned z = 0; z <= 16; ++z)
	{
		for (unsigned x = 0; x <= 16; ++x)
		{
			auto &cell = grid->sample({x, z});
			cell[0] = {&first, static_cast<float>(x + 1)};
			cell[1] = {&second, static_cast<float>(z + 1)};
			cell.normalize();
		}
	}
	EXPECT_EQ(grid->interpolate({2, 2}).dominant(), &first);
	micro("influence_direct", Points, [&](std::size_t i) {
		const auto &cell = grid->sample({static_cast<unsigned>(i % 16), static_cast<unsigned>(i / 16)});
		return cell[0].weight + 2.0 * cell[1].weight;
	});
	gridPoints("influence_aligned", [&](const spk::Vector2 &p) {
		const auto cell = grid->interpolate(p);
		return cell[0].weight + 2.0 * cell[1].weight;
	});
	gridPoints("influence_fractional", [&](const spk::Vector2 &p) {
		const auto cell = grid->interpolate(p + spk::Vector2{0.25f, 0.5f});
		return cell[0].weight + 2.0 * cell[1].weight;
	});
	gridPoints("influence_dominant_and_cast", [&](const spk::Vector2 &p) {
		const auto *selected = dynamic_cast<const Biome *>(grid->interpolate(p).dominant());
		return selected == &first ? 1.0 : (selected == &second ? 2.0 : 0.0);
	});
}

TEST(VoxelGenerationBenchmark, StrataMaterialAndThicknessSampling)
{
	FlatBiome fixed, weighted, noise, variable, combined, custom;
	configureLayers(fixed, false, false, false);
	configureLayers(weighted, true, false, false);
	configureLayers(noise, true, true, false);
	configureLayers(variable, false, false, true);
	configureLayers(combined, true, true, true);
	configureLayers(custom, true, false, false);
	for (auto &layer : custom.strata())
	{
		layer.distribution = Biome::Stratum::Distribution::Custom{[](const spk::Vector2 &p) {
			return p.x / 16.0f;
		}};
	}
	measureLayers("strata_fixed_single", fixed);
	measureLayers("strata_fixed_weighted", weighted);
	measureLayers("strata_perlin_material", noise);
	measureLayers("strata_variable_thickness", variable);
	measureLayers("strata_perlin_combined", combined);
	measureLayers("strata_custom_material", custom);
	std::size_t layers = 0;
	fixed.sampleStrata({}, [&](const Biome::Layer &layer) {
		EXPECT_EQ(layer.voxelID, showcase::Grass);
		++layers;
	});
	EXPECT_EQ(layers, 3u);
}

TEST(VoxelGenerationBenchmark, StrataInstanceAcquisitionAndRelease)
{
	FlatBiome biome;
	configureLayers(biome, false, false, false);
	std::vector<double> acquire, release;
	for (std::size_t repeat = 0; repeat <= MicroSamples; ++repeat)
	{
		const auto start = Clock::now();
		auto grid = Strata::Grid::obtain({16, 16});
		for (std::size_t i = 0; i < Points; ++i)
		{
			grid->resolve(spk::Vector2UInt{static_cast<std::uint32_t>(i % 16), static_cast<std::uint32_t>(i / 16)}, biome, point(i), 17.75);
		}
		const double acquisition = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
		for (const auto &[position, instance] : *grid)
		{
			EXPECT_EQ(instance->firstEmptyAbove(), 18);
			EXPECT_EQ(instance->voxelIDAt(18), 0u);
			EXPECT_EQ(instance->voxelIDAt(17), showcase::Grass);
		}
		const auto releaseStart = Clock::now();
		grid = {};
		const double released = std::chrono::duration<double, std::milli>(Clock::now() - releaseStart).count();
		if (repeat != 0)
		{
			acquire.push_back(acquisition);
			release.push_back(released);
		}
	}
	report("strata_acquire_256", std::move(acquire));
	report("strata_release_256", std::move(release));
}

TEST(VoxelGenerationBenchmark, StrataVerticalLookup)
{
	FlatBiome biome;
	configureLayers(biome, false, false, false);
	biome.strata()[1].materials = {{showcase::Soil, 1}};
	biome.strata()[2].materials = {{showcase::Rock, 1}};
	auto grid = Strata::Grid::obtain({1, 1});
	grid->resolve(spk::Vector2UInt{0, 0}, biome, {}, 17.75);
	const auto &instance = grid->at({0, 0});
	EXPECT_EQ(instance->voxelIDAt(17), showcase::Grass);
	EXPECT_EQ(instance->voxelIDAt(16), showcase::Soil);
	EXPECT_EQ(instance->voxelIDAt(14), showcase::Rock);
	micro("strata_vertical_lookup", 4096, [&](std::size_t i) {
		return instance->voxelIDAt(static_cast<double>(i % 32));
	});
}

TEST(VoxelGenerationBenchmark, StrataConcurrentAcquisition)
{
	FlatBiome biome;
	configureLayers(biome, false, false, false);
	const auto available = std::max(1u, std::thread::hardware_concurrency());
	for (const unsigned workers : {1u, 2u, 4u, 8u, 16u})
	{
		if (workers > available)
		{
			continue;
		}
		spk::WorkerPool pool(workers);
		std::vector<double> timings;
		for (std::size_t repeat = 0; repeat <= MicroSamples; ++repeat)
		{
			std::vector<spk::Task<std::uint64_t>::Answer> answers;
			answers.reserve(workers);
			const auto start = Clock::now();
			for (unsigned worker = 0; worker < workers; ++worker)
			{
				answers.push_back(pool.submit([&, worker] {
					auto grid = Strata::Grid::obtain({static_cast<std::uint32_t>(1024 / workers), 1});
					std::uint64_t checksum = 0;
					for (std::size_t i = worker; i < 1024; i += workers)
					{
						const spk::Vector2UInt local{static_cast<std::uint32_t>(i / workers), 0};
						grid->resolve(local, biome, point(i % Points), 17.75);
						checksum += grid->at(local)->voxelIDAt(17);
					}
					return checksum;
				}));
			}
			std::uint64_t checksum = 0;
			for (const auto &answer : answers)
			{
				checksum += answer.get();
			}
			const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			EXPECT_EQ(checksum, 1024u * showcase::Grass);
			if (repeat != 0)
			{
				timings.push_back(elapsed);
			}
		}
		report("strata_concurrent_1024_workers_" + std::to_string(workers), std::move(timings));
	}
}

TEST(VoxelGenerationBenchmark, PrefabSpatialQueriesAndCandidates)
{
	spk::World::Biome::Registry registry;
	registry.add<showcase::LandscapeBiome>("woods", showcase::Landscape::Plains);
	showcase::Distribution distribution(showcase::terrain::Seed);
	distribution.bind(&registry);
	const spk::Vector2Int size{16, 16};
	const auto sources = distribution.sources({}, size);
	ASSERT_FALSE(sources.empty());
	gridPoints("prefab_sources", [&](const spk::Vector2 &p) {
		return distribution.sources({static_cast<int>(p.x), static_cast<int>(p.y)}, size).size();
	});
	micro("prefab_terrain", Points, [&](std::size_t) {
		return distribution.terrain(sources, size).size();
	});
	gridPoints("prefab_candidates", [&](const spk::Vector2 &p) {
		std::size_t count = 0;
		for (std::size_t rule = 0; rule < distribution.rules().size(); ++rule)
		{
			distribution.visit(rule, {static_cast<int>(p.x), static_cast<int>(p.y)}, size, [&](const auto &candidate) {
				count += 1 + candidate.choice.prefab.volume().idAt({});
			});
		}
		return count;
	});
}

TEST(VoxelGenerationBenchmark, PrefabApplicationLocalAndClipped)
{
	const auto definitions = showcase::registry();
	const auto prefab = showcase::tree(12, false);
	for (const auto x : {8, 15, 16})
	{
		std::vector<double> timings;
		for (std::size_t repeat = 0; repeat <= MicroSamples; ++repeat)
		{
			spk::Voxel::Volume::Builder builder({16, 16, 16});
			builder.bind(definitions);
			const spk::Voxel::Prefab::Placement placement{prefab, {x, 1, 8}};
			const auto start = Clock::now();
			placement.apply(builder, {});
			const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			const auto volume = builder.build();
			std::size_t occupied = 0;
			for (unsigned z = 0; z < 16; ++z)
			{
				for (unsigned y = 0; y < 16; ++y)
				{
					for (unsigned localX = 0; localX < 16; ++localX)
					{
						occupied += volume.idAt({localX, y, z}) != 0;
					}
				}
			}
			EXPECT_GT(occupied, 0u);
			if (repeat != 0)
			{
				timings.push_back(elapsed);
			}
		}
		report("prefab_application_x_" + std::to_string(x), std::move(timings));
	}
}

TEST(VoxelGenerationBenchmark, VolumePreparationFillAndPublication)
{
	const auto definitions = showcase::registry();
	std::vector<double> prepare, fill, publish;
	for (std::size_t repeat = 0; repeat <= MicroSamples; ++repeat)
	{
		const auto start = Clock::now();
		spk::Voxel::Volume::Builder builder({16, 16, 16});
		builder.bind(definitions);
		const auto fillStart = Clock::now();
		for (unsigned z = 0; z < 16; ++z)
		{
			for (unsigned y = 0; y < 16; ++y)
			{
				for (unsigned x = 0; x < 16; ++x)
				{
					builder.set({x, y, z}, y < 8 ? showcase::Rock : showcase::Soil);
				}
			}
		}
		const auto publishStart = Clock::now();
		const auto volume = builder.build();
		const auto end = Clock::now();
		EXPECT_EQ(volume.idAt({0, 0, 0}), showcase::Rock);
		EXPECT_EQ(volume.idAt({15, 15, 15}), showcase::Soil);
		if (repeat != 0)
		{
			prepare.push_back(std::chrono::duration<double, std::milli>(fillStart - start).count());
			fill.push_back(std::chrono::duration<double, std::milli>(publishStart - fillStart).count());
			publish.push_back(std::chrono::duration<double, std::milli>(end - publishStart).count());
		}
	}
	report("volume_prepare", std::move(prepare));
	report("volume_fill_4096", std::move(fill));
	report("volume_publish", std::move(publish));
}

namespace
{
	class SyntheticBiome final : public Biome
	{
	private:
		float _height;
		bool _noise;
		spk::Perlin _perlin{showcase::terrain::Seed};

	public:
		SyntheticBiome(float height, bool noise, bool complexLayers) :
			_height(height),
			_noise(noise)
		{
			_perlin.setOctaves(2);
			_perlin.setFrequency(0.045f);
			configureLayers(*this, complexLayers, complexLayers, complexLayers);
		}

		float groundHeight(const spk::Vector2 &p) const override
		{
			return _height + (_noise ? _perlin.sample2D(p.x, p.y, -3.0f, 3.0f) : 0.0f);
		}
	};

	class SyntheticGenerator final : public spk::World::Voxel::Biome::Generator<Chunk, 4>
	{
	private:
		using DistributionData = std::array<const spk::World::SurfaceBiome *, 4>;

		class Distribution final : public DistributionPass<DistributionData>
		{
		private:
			std::size_t _influences;

		public:
			Distribution(float scale, std::size_t influences) :
				_influences(influences)
			{
				setScale(scale);
			}

		protected:
			DistributionData _prepareDistribution(const spk::World::Biome::Registry &registry) const override
			{
				DistributionData result{};
				for (std::size_t i = 0; i < _influences; ++i)
				{
					result[i] = dynamic_cast<const spk::World::SurfaceBiome *>(registry.get("biome_" + std::to_string(i)));
				}
				return result;
			}

			void _distribute(const spk::Vector2 &, const DistributionData &biomes, Cell &cell) const override
			{
				for (std::size_t i = 0; i < _influences; ++i)
				{
					cell[i] = {biomes[i], static_cast<float>(i + 1)};
				}
			}
		};

		spk::World::Biome::Registry _biomes;

	public:
		SyntheticGenerator(const showcase::terrain::Registry &definitions, float scale, std::size_t influences, bool noise, bool complexLayers, bool weighted)
		{
			for (std::size_t i = 0; i < influences; ++i)
			{
				_biomes.add<SyntheticBiome>("biome_" + std::to_string(i), 17.75f + static_cast<float>(i), noise, complexLayers);
			}
			bind(&_biomes);
			bind(&definitions);
			addPass<Distribution>(scale, influences);
			addPass<CombinationPass>(weighted ? HeightCombination::Weighted : HeightCombination::Dominant);
			addPass<StrataGeneration>(weighted ? BiomeSelection::Weighted : BiomeSelection::Dominant, showcase::terrain::Seed);
			addPass<Application>();
		}
	};

	void measureSynthetic(float scale, std::size_t influences, bool noise, bool complexLayers, bool weighted)
	{
		const auto definitions = showcase::registry();
		SyntheticGenerator generator(definitions, scale, influences, noise, complexLayers, weighted);
		Series cold, warmColumn, regenerated;
		for (std::size_t i = 0; i < CacheSamples; ++i)
		{
			const Coordinate coordinate{static_cast<int>(i % 10) - 5, 1, static_cast<int>(i / 10) - 2};
			SCOPED_TRACE(i);
			generator.flush();
			VolumeSample expected, actual;
			capture(cold, generator, coordinate, true, false, expected);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			generator.flush();
			ASSERT_TRUE(generator.generate({coordinate.x, 0, coordinate.z}));
			capture(warmColumn, generator, coordinate, false, false, actual);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			EXPECT_TRUE(actual == expected);
			capture(regenerated, generator, coordinate, false, false, actual);
			ASSERT_FALSE(::testing::Test::HasFatalFailure());
			EXPECT_TRUE(actual == expected);
			if (!noise && !complexLayers && influences == 1)
			{
				EXPECT_EQ(spk::Voxel::Volume::PackedCell::definitionId(expected.cells[0]), showcase::Grass);
				EXPECT_EQ(spk::Voxel::Volume::PackedCell::definitionId(expected.cells[2 * 16]), 0u);
			}
		}
		reportSeries("cold", cold);
		reportSeries("warm_column", warmColumn);
		reportSeries("regenerated", regenerated);
	}
}

TEST(VoxelGenerationBenchmark, SyntheticFlatSingleBiome)
{
	measureSynthetic(1.0f, 1, false, false, false);
}

TEST(VoxelGenerationBenchmark, SyntheticFlatFourInfluencesDominant)
{
	measureSynthetic(1.0f, 4, false, false, false);
}

TEST(VoxelGenerationBenchmark, SyntheticFlatFourInfluencesWeighted)
{
	measureSynthetic(1.0f, 4, false, false, true);
}

TEST(VoxelGenerationBenchmark, SyntheticPerlinHeightOnly)
{
	measureSynthetic(1.0f, 1, true, false, false);
}

TEST(VoxelGenerationBenchmark, SyntheticPerlinStrataOnly)
{
	measureSynthetic(1.0f, 1, false, true, false);
}

TEST(VoxelGenerationBenchmark, SyntheticFullPerlinWeighted)
{
	measureSynthetic(1.0f, 4, true, true, true);
}

TEST(VoxelGenerationBenchmark, SyntheticCoarseGrid)
{
	measureSynthetic(2.0f, 4, true, true, true);
}

TEST(VoxelGenerationBenchmark, SyntheticFineGrid)
{
	measureSynthetic(0.5f, 4, true, true, true);
}

TEST(VoxelGenerationBenchmark, StrataRetainedWorkingSetGrowth)
{
	FlatBiome biome;
	configureLayers(biome, false, false, false);
	std::vector<Strata::Grid::Lease> grids;
	grids.reserve(MicroSamples);
	std::vector<double> acquisitions, releases;
	for (std::size_t batch = 0; batch < MicroSamples; ++batch)
	{
		const auto start = Clock::now();
		auto grid = Strata::Grid::obtain({16, 16});
		for (std::size_t i = 0; i < Points; ++i)
		{
			grid->resolve(spk::Vector2UInt{static_cast<std::uint32_t>(i % 16), static_cast<std::uint32_t>(i / 16)}, biome, point(i), 17.75);
		}
		grids.push_back(std::move(grid));
		acquisitions.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
	}
	ASSERT_EQ(grids.size(), MicroSamples);
	for (const auto &grid : grids)
	{
		ASSERT_EQ(grid->count(), Points);
		for (const auto &[position, instance] : *grid)
		{
			EXPECT_EQ(instance->voxelIDAt(17), showcase::Grass);
		}
	}
	for (std::size_t batch = 0; batch < MicroSamples; ++batch)
	{
		const auto start = Clock::now();
		grids.pop_back();
		releases.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
	}
	EXPECT_TRUE(grids.empty());
	report("strata_retained_growth_256", std::move(acquisitions));
	report("strata_retained_release_256", std::move(releases));
}
