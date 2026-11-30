#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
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
		const double median = timings[timings.size() / 2];
		const double p95 = timings[(timings.size() * 95 + 99) / 100 - 1];
		const double maximum = timings.back();
		const double mean = std::accumulate(timings.begin(), timings.end(), 0.0) / timings.size();
		const auto overBudget = std::count_if(timings.begin(), timings.end(), [](double duration) {
			return duration > TargetMilliseconds;
		});
		std::cout << std::fixed << std::setprecision(3)
				  << "[Generation] " << name << " | samples=" << timings.size()
				  << " | mean=" << mean << " ms | median=" << median << " ms | p95=" << p95
				  << " ms | max=" << maximum << " ms | over 1 ms=" << overBudget << '\n';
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

	void measureLandscape(showcase::Landscape type, bool prefabs, int maximumY)
	{
		const auto definitions = showcase::registry();
		Generator generator(definitions, type, Generator::Settings{.prefabs = prefabs});
		std::vector<Coordinate> coordinates;
		for (const int x : {-2, 0, 1})
		{
			for (const int z : {-1, 1})
			{
				for (int y = 0; y <= maximumY; ++y)
				{
					coordinates.push_back({x, y, z});
				}
			}
		}
		measure(generator, coordinates, prefabs);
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
			std::cout << "[WorkerScaling] workers=" << count << " | pass=" << name << " | accumulated active=" << work << " ms/batch\\n";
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
