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
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "../../../Common/voxel/biome_showcase_generation.hpp"

namespace
{
	namespace showcase = sparkle_test::biome_showcase;
	using Coordinate = showcase::terrain::Coordinate;
	using Chunk = showcase::terrain::Chunk;
	using Clock = std::chrono::steady_clock;
	using Generator = showcase::Generator;

	constexpr double TargetMilliseconds = 1.0;
	constexpr std::size_t Repeats = 5;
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

	void report(const std::string &name, std::vector<double> timings)
	{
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
				  << " ms | p95=" << p95 << " ms | p99=" << p99 << " ms | total=" << total << " ms | max=" << maximum << " ms | over 1 ms=" << overBudget << '\n';
		::testing::Test::RecordProperty(name + "_samples", std::to_string(timings.size()));
		::testing::Test::RecordProperty(name + "_min_ms", std::to_string(minimum));
		::testing::Test::RecordProperty(name + "_stddev_ms", std::to_string(deviation));
		::testing::Test::RecordProperty(name + "_p99_ms", std::to_string(p99));
		::testing::Test::RecordProperty(name + "_total_ms", std::to_string(total));
		::testing::Test::RecordProperty(name + "_mean_ms", std::to_string(mean));
		::testing::Test::RecordProperty(name + "_median_ms", std::to_string(median));
		::testing::Test::RecordProperty(name + "_p95_ms", std::to_string(p95));
		::testing::Test::RecordProperty(name + "_max_ms", std::to_string(maximum));
		::testing::Test::RecordProperty(name + "_over_budget", std::to_string(overBudget));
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

	void measure(Generator &generator, std::span<const Coordinate> coordinates, bool expectPrefabs, bool everyChunk = false)
	{
		std::vector<double> cold, warm;
		PassTimings coldPasses, warmPasses;
		std::size_t prefabVoxels = 0;
		for (const auto &coordinate : coordinates)
		{
			generator.flush();
			const auto reference = generator.generate(coordinate);
			ASSERT_TRUE(reference);
			const auto expected = sample(*reference);
			prefabVoxels += expected.prefabVoxels;
			if (everyChunk)
			{
				EXPECT_GT(expected.prefabVoxels, 0u);
			}
			for (std::size_t repeat = 0; repeat < Repeats; ++repeat)
			{
				// Reset column data outside the timed interval. Worker services and
				// the asset registry stay initialized, as they do during streaming.
				generator.flush();
				const auto beforeCold = generator.profiler().timeMeasurementSummaries();
				auto start = Clock::now();
				const auto first = generator.generate(coordinate);
				cold.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
				const auto afterCold = generator.profiler().timeMeasurementSummaries();
				ASSERT_TRUE(afterCold.contains("Height combination"));
				ASSERT_EQ(afterCold.at(Generator::GenerationMeasurement).nbSample, beforeCold.at(Generator::GenerationMeasurement).nbSample + 1);
				collectPassTimings(coldPasses, beforeCold, afterCold, cold.size() - 1);
				ASSERT_TRUE(first);
				EXPECT_TRUE(sample(*first) == expected);

				start = Clock::now();
				const auto second = generator.generate(coordinate);
				warm.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
				const auto afterWarm = generator.profiler().timeMeasurementSummaries();
				ASSERT_EQ(afterWarm.at(Generator::GenerationMeasurement).nbSample, afterCold.at(Generator::GenerationMeasurement).nbSample + 1);
				collectPassTimings(warmPasses, afterCold, afterWarm, warm.size() - 1);
				ASSERT_TRUE(second);
				EXPECT_TRUE(sample(*second) == expected);
			}
		}
		EXPECT_EQ(prefabVoxels > 0, expectPrefabs);
		::testing::Test::RecordProperty("prefab_voxels", std::to_string(prefabVoxels));
		for (auto &[name, samples] : coldPasses)
		{
			EXPECT_EQ(samples.size(), cold.size());
			auto key = name;
			std::replace(key.begin(), key.end(), ' ', '_');
			report("cold_pass_" + key, std::move(samples));
		}
		report("cold", std::move(cold));
		for (auto &[name, samples] : warmPasses)
		{
			EXPECT_EQ(samples.size(), warm.size());
			auto key = name;
			std::replace(key.begin(), key.end(), ' ', '_');
			report("warm_pass_" + key, std::move(samples));
		}
		report("warm", std::move(warm));
	}


	using Summaries = spk::Profiler::TimeMeasurementSummaries;

	struct Series
	{
		std::vector<double> latency;
		std::vector<Coordinate> coordinates;
		PassTimings passes;
		std::map<std::string, std::size_t> executions;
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

	void capture(Series &series, Generator &generator, const Coordinate &coordinate, bool cold, bool prefabs, VolumeSample &output)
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
			series.executions[name] += summary.nbSample - previous.nbSample;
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
		report(name, series.latency);
		for (auto &[pass, samples] : series.passes)
		{
			samples.resize(CacheSamples, 0.0);
			auto key = pass;
			std::replace(key.begin(), key.end(), ' ', '_');
			std::replace(key.begin(), key.end(), '/', '_');
			const auto count = series.executions.at(pass);
			const auto total = std::accumulate(samples.begin(), samples.end(), 0.0);
			const std::string prefix = name + "_pass_" + key;
			::testing::Test::RecordProperty(prefix + "_executions", std::to_string(count));
			::testing::Test::RecordProperty(prefix + "_mean_ms_per_execution", std::to_string(count == 0 ? 0.0 : total / count));
			std::cout << "[Generation executions] " << prefix << " | count=" << count
					  << " | mean ms/execution=" << (count == 0 ? 0.0 : total / count) << '\n';
			report(prefix, std::move(samples));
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
		if (!prefabs && type != showcase::Landscape::Sea && type != showcase::Landscape::Coast)
		{
			EXPECT_EQ(prefabVoxels, 0u);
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
		const std::array coordinates{Coordinate{0, 0, 0}};
		// In the neighbor case there is no permitted source in the target
		// column, so any resulting prefab voxel must originate externally.
		measure(generator, coordinates, true, true);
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
		for (int repeat = 0; repeat < 3; ++repeat)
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
		for (const auto &[name, samples] : passTimings)
		{
			const auto work = std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size();
			std::cout << "[WorkerScaling] workers=" << count << " | pass=" << name << " | accumulated active=" << work << " ms/batch\n";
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
