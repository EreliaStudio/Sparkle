#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numeric>
#include <iomanip>
#include <optional>
#include <utility>
#include <vector>

#include "../Common/collision/jolt_reference.hpp"
#include "../Common/collision/voxel_mesh_comparison_fixture.hpp"
#include "engine/entity3d.hpp"
#include "system/services.hpp"
#include "voxel/mesher.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;
	using JoltWorld = sparkle_test::jolt_reference::World;

	using namespace sparkle_test::voxel_mesh_comparison;

	struct Query
	{
		bool resolved;
		std::optional<double> fraction;
	};

	Query sparkleCast(EngineHeadless &engine, MeshCollider &moving, const Vector3 &motion)
	{
		const auto report = services(&engine)->shapeCast->cast(moving, {motion.x, motion.y, motion.z});
		return {report.unresolved.empty(), report.hits.empty() ? std::nullopt : std::optional<double>(report.hits.front().geometry.time)};
	}

	void check(const Query &result, const std::optional<double> &expected, double tolerance)
	{
		EXPECT_TRUE(result.resolved);
		ASSERT_EQ(result.fraction.has_value(), expected.has_value());
		if (expected)
		{
			EXPECT_NEAR(*result.fraction, *expected, tolerance);
		}
	}

	struct Timing
	{
		double median;
		double p95;
		double mean;
		double max;
	};

	Timing summarize(std::vector<double> samples)
	{
		std::sort(samples.begin(), samples.end());
		return {(samples[14] + samples[15]) / 2, samples[28], std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size(), samples.back()};
	}

	template <typename Cast>
	double sample(Cast cast, const std::optional<double> &expected, double tolerance)
	{
		// Batch to reduce clock overhead; all result checking is outside the timer.
		std::array<Query, 256> results;
		const auto start = Clock::now();
		for (auto &result : results)
		{
			result = cast();
		}
		const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / results.size();
		for (const auto &result : results)
		{
			check(result, expected, tolerance);
		}
		return elapsed;
	}
}

TEST(JoltComparisonBenchmark, ConvexTriangleMeshAgainstVoxelTunnel)
{
	for (const int count : {1, 16, 64, 256})
	{
		for (const bool octahedron : {false, true})
		{
			for (const auto &scenario : scenarios)
			{
				SCOPED_TRACE(count);
				SCOPED_TRACE(octahedron);
				SCOPED_TRACE(scenario.name);
				const auto geometry = repeatMesh(tunnel(scenario.blocked), count);
				const auto sourceMesh = probe(octahedron);
				const Vector3 start = scenario.start + Vector3{0, 0, 10.f * (count - 1)};
				EngineHeadless engine;
				Entity3D source("convex triangle surface"), target("voxel tunnel");
				auto &moving = source.addComponent<MeshCollider>();
				moving.bind(sourceMesh);
				target.addComponent<MeshCollider>().bind(geometry);
				source.transform().place(start);
				engine.addEntity(&source);
				engine.addEntity(&target);
				JoltWorld world;
				world.mesh(geometry, {});
				world.optimize();
				JPH::Array<JPH::Vec3> points;
				for (const auto &vertex : sourceMesh.vertices())
				{
					points.push_back(sparkle_test::jolt_reference::vector(vertex));
				}
				const auto hull = JPH::ConvexHullShapeSettings(points, 0.f).Create();
				ASSERT_FALSE(hull.HasError());
				const auto spark = [&] { return sparkleCast(engine, moving, scenario.motion); };
				const auto jolt = [&] { return Query{true, world.castShape(*hull.Get().GetPtr(), start, scenario.motion)}; };
				const auto s = spark(), j = jolt();
				check(s, scenario.expected, 1e-5);
				check(j, scenario.expected, 0.005);
				std::vector<double> sparkleSamples, joltSamples;
				for (int i = 0; i < 33; ++i)
				{
					double a, b;
					if (i % 2 == 0)
					{
						a = sample(spark, scenario.expected, 1e-5);
						b = sample(jolt, scenario.expected, 0.005);
					}
					else
					{
						b = sample(jolt, scenario.expected, 0.005);
						a = sample(spark, scenario.expected, 1e-5);
					}
					if (i >= 3)
					{
						sparkleSamples.push_back(a);
						joltSamples.push_back(b);
					}
				}
				const auto a = summarize(std::move(sparkleSamples)), b = summarize(std::move(joltSamples));
				ASSERT_GT(b.median, 0);
				std::cout << std::setprecision(10) << "[Voxel mesh comparison] scenario=" << scenario.name << " probe=" << (octahedron ? "octahedron" : "box_surface")
						  << " chunks=" << count << " triangles=" << geometry.indexCount() / 3 << " source_triangles=" << sourceMesh.indexCount() / 3
						  << " sparkle_median_ms=" << a.median << " sparkle_p95_ms=" << a.p95 << " jolt_median_ms=" << b.median << " jolt_p95_ms=" << b.p95
						  << " sparkle_mean_ms=" << a.mean << " jolt_mean_ms=" << b.mean << " sparkle_max_ms=" << a.max << " jolt_max_ms=" << b.max
						  << " ratio=" << a.median / b.median << " expected_hit=" << scenario.expected.has_value()
						  << " sparkle_hit=" << s.fraction.has_value() << " jolt_hit=" << j.fraction.has_value()
						  << " sparkle_fraction=" << s.fraction.value_or(-1) << " jolt_fraction=" << j.fraction.value_or(-1)
						  << " fraction_error=" << (s.fraction && j.fraction ? std::abs(*s.fraction - *j.fraction) : -1) << '\n';
			}
		}
	}
}

TEST(JoltComparisonBenchmark, ArbitraryConcaveSurfaces)
{
	const auto sourceMesh = fork();
	for (const int count : {1, 16, 64, 256})
	{
		for (const bool hit : {false, true})
		{
			SCOPED_TRACE(count);
			SCOPED_TRACE(hit);
			const auto geometry = repeatMesh(posts(), count);
			EngineHeadless engine;
			Entity3D source("concave fork"), target("disjoint voxel posts");
			auto &moving = source.addComponent<MeshCollider>();
			moving.bind(sourceMesh);
			target.addComponent<MeshCollider>().bind(geometry);
			source.transform().place({-4, 0, 10.f * (count - 1)});
			engine.addEntity(&source);
			engine.addEntity(&target);
			const Vector3 motion{hit ? 4.f : 2.5f, 0, 0};
			const std::optional<double> expected = hit ? std::optional<double>(0.75) : std::nullopt;
			JoltWorld world;
			world.mesh(geometry, {});
			world.optimize();
			const auto compound = sparkle_test::jolt_reference::forkCompound();
			ASSERT_FALSE(compound.HasError());
			const Vector3 origin{-4, 0, 10.f * (count - 1)};
			const auto spark = [&] {
				return sparkleCast(engine, moving, motion);
			};
			const auto jolt = [&] {
				return Query{true, world.castShape(*compound.Get().GetPtr(), origin, motion)};
			};
			const auto s = spark(), j = jolt();
			check(s, expected, 1e-5);
			check(j, expected, 0.005);
			std::vector<double> sparkleSamples, joltSamples;
			for (int i = 0; i < 33; ++i)
			{
				double a, b;
				if (i % 2 == 0)
				{
					a = sample(spark, expected, 1e-5);
					b = sample(jolt, expected, 0.005);
				}
				else
				{
					b = sample(jolt, expected, 0.005);
					a = sample(spark, expected, 1e-5);
				}
				if (i >= 3)
				{
					sparkleSamples.push_back(a);
					joltSamples.push_back(b);
				}
			}
			const auto a = summarize(std::move(sparkleSamples)), b = summarize(std::move(joltSamples));
			ASSERT_GT(b.median, 0);
			std::cout << std::setprecision(10) << "[Concave mesh benchmark] scenario=" << (hit ? "fork_bridge_hit" : "fork_cavity_clear")
					  << " chunks=" << count << " triangles=" << geometry.indexCount() / 3 << " source_triangles=" << sourceMesh.indexCount() / 3
					  << " sparkle_median_ms=" << a.median << " sparkle_p95_ms=" << a.p95 << " jolt_median_ms=" << b.median << " jolt_p95_ms=" << b.p95
					  << " sparkle_mean_ms=" << a.mean << " jolt_mean_ms=" << b.mean << " sparkle_max_ms=" << a.max << " jolt_max_ms=" << b.max
					  << " ratio=" << a.median / b.median << " expected_hit=" << expected.has_value()
					  << " sparkle_hit=" << s.fraction.has_value() << " jolt_hit=" << j.fraction.has_value()
					  << " sparkle_fraction=" << s.fraction.value_or(-1) << " jolt_fraction=" << j.fraction.value_or(-1)
					  << " fraction_error=" << (s.fraction && j.fraction ? std::abs(*s.fraction - *j.fraction) : -1)
					  << " jolt=compound_3_boxes" << '\n';
		}
	}
}
