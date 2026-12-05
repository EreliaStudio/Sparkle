#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <optional>
#include <utility>
#include <vector>

#include "../Common/collision/jolt_reference.hpp"
#include "engine/entity3d.hpp"
#include "system/services.hpp"
#include "voxel/mesher.hpp"

namespace
{
	using namespace spk;
	using Clock = std::chrono::steady_clock;
	using JoltWorld = sparkle_test::jolt_reference::World;

	template <typename Predicate>
	Geometry::Mesh voxelSurface(const Vector3UInt &size, Predicate occupied)
	{
		const auto registry = sparkle_test::capsule_terrain::definitions();
		Voxel::Volume::Builder volume(size);
		volume.bind(registry);
		for (std::uint32_t x = 0; x < size.x; ++x)
		{
			for (std::uint32_t y = 0; y < size.y; ++y)
			{
				for (std::uint32_t z = 0; z < size.z; ++z)
				{
					if (occupied(x, y, z))
					{
						volume.set({x, y, z}, 1);
					}
				}
			}
		}
		return Voxel::Mesher{}.bake(volume.build(), registry).depthMesh();
	}

	Geometry::Mesh tunnel(bool blocked)
	{
		// Floor, two side walls and a roof, all baked by the production mesher.
		// The traversable void is x=2..6, y=1..3, z=3..5.
		return voxelSurface({8, 4, 8}, [blocked](auto x, auto y, auto z) {
			const bool walls = x >= 2 && x < 6 && (z == 2 || z == 5) && (y == 1 || y == 2);
			const bool roof = x >= 2 && x < 6 && z >= 2 && z <= 5 && y == 3;
			const bool backWall = blocked && x == 6 && z >= 3 && z <= 4 && (y == 1 || y == 2);
			return y == 0 || walls || roof || backWall;
		});
	}

	Geometry::Mesh fork()
	{
		// Connected U-shaped mesh: a post can enter the empty space between
		// the prongs without touching any surface.
		return voxelSurface({3, 1, 5}, [](auto x, auto, auto z) {
			return x == 0 || z == 0 || z == 4;
		});
	}

	Geometry::Mesh posts()
	{
		// Two disjoint surfaces, neither replaced by a convex envelope.
		return voxelSurface({1, 1, 7}, [](auto, auto, auto z) {
			return z == 2 || z == 6;
		});
	}

	Geometry::Mesh repeatMesh(const Geometry::Mesh &mesh, int count)
	{
		Geometry::Mesh::Builder builder;
		builder.reserve(mesh.vertexCount() * count, mesh.indexCount() * count);
		const auto vertices = mesh.vertices();
		const auto indices = mesh.indices();
		for (int i = 0; i < count; ++i)
		{
			const auto offset = builder.addGeneratedVertices(vertices.size(), [&](std::size_t j) {
				return vertices[j] + Vector3{0, 0, 10.f * i};
			});
			for (std::size_t j = 0; j < indices.size(); j += 3)
			{
				builder.addTriangle(offset + indices[j], offset + indices[j + 1], offset + indices[j + 2]);
			}
		}
		return std::move(builder).build();
	}

	Geometry::Mesh probe(bool octahedron)
	{
		Geometry::Mesh::Builder builder;
		constexpr float h = 0.25f;
		if (octahedron)
		{
			const std::array<Vector3, 6> vertices{Vector3{h, 0, 0}, {-h, 0, 0}, {0, h, 0}, {0, -h, 0}, {0, 0, h}, {0, 0, -h}};
			const auto first = builder.addVertices(vertices);
			for (const auto &face : std::array<std::array<unsigned, 3>, 8>{{{0, 2, 4}, {0, 4, 3}, {0, 3, 5}, {0, 5, 2}, {1, 4, 2}, {1, 3, 4}, {1, 5, 3}, {1, 2, 5}}})
			{
				builder.addTriangle(first + face[0], first + face[1], first + face[2]);
			}
		}
		else
		{
			const std::array<Vector3, 8> vertices{Vector3{-h, -h, -h}, {h, -h, -h}, {h, h, -h}, {-h, h, -h}, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h}};
			const auto first = builder.addVertices(vertices);
			for (const auto &face : std::array<std::array<unsigned, 3>, 12>{{{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4}, {3, 7, 6}, {3, 6, 2}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}}})
			{
				builder.addTriangle(first + face[0], first + face[1], first + face[2]);
			}
		}
		return std::move(builder).build();
	}

	struct Scenario
	{
		const char *name;
		bool blocked;
		Vector3 start;
		Vector3 motion;
		std::optional<double> expected;
	};

	const std::array<Scenario, 5> scenarios{{
		{"tunnel_clear", false, {0.5f, 2, 4}, {7, 0, 0}, std::nullopt},
		{"tunnel_frame", false, {0.5f, 2, 2.5f}, {7, 0, 0}, 1.25 / 7},
		{"tunnel_backwall", true, {0.5f, 2, 4}, {7, 0, 0}, 0.75},
		{"tunnel_ceiling", false, {3.5f, 2, 4}, {0, 1.5f, 0}, 0.5},
		{"tunnel_reverse", false, {7.5f, 2, 2.5f}, {-7, 0, 0}, 1.25 / 7}}};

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
	};

	Timing summarize(std::vector<double> samples)
	{
		std::sort(samples.begin(), samples.end());
		return {(samples[14] + samples[15]) / 2, samples[28]};
	}

	template <typename Cast>
	double sample(Cast cast, const std::optional<double> &expected, double tolerance)
	{
		// Batch to reduce clock overhead; all result checking is outside the timer.
		std::array<Query, 16> results;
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
				const auto jolt = [&] { return Query{true, world.castConvex(*hull.Get().GetPtr(), start, scenario.motion)}; };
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
				std::cout << "[Voxel mesh comparison] scenario=" << scenario.name << " probe=" << (octahedron ? "octahedron" : "box_surface")
						  << " chunks=" << count << " triangles=" << geometry.indexCount() / 3 << " source_triangles=" << sourceMesh.indexCount() / 3
						  << " sparkle_median_ms=" << a.median << " sparkle_p95_ms=" << a.p95 << " jolt_median_ms=" << b.median << " jolt_p95_ms=" << b.p95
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
			const auto cast = [&] { return sparkleCast(engine, moving, motion); };
			std::vector<double> samples;
			for (int i = 0; i < 33; ++i)
			{
				const double elapsed = sample(cast, expected, 1e-5);
				if (i >= 3)
				{
					samples.push_back(elapsed);
				}
			}
			const auto timing = summarize(std::move(samples));
			std::cout << "[Concave mesh benchmark] scenario=" << (hit ? "fork_bridge_hit" : "fork_cavity_clear")
					  << " chunks=" << count << " triangles=" << geometry.indexCount() / 3 << " source_triangles=" << sourceMesh.indexCount() / 3
					  << " sparkle_median_ms=" << timing.median << " sparkle_p95_ms=" << timing.p95 << " jolt=unsupported" << '\n';
		}
	}
}
