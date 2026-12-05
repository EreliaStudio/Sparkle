#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <numeric>
#include <type_traits>
#include <utility>
#include <vector>

#include "../Common/collision/capsule_terrain_fixture.hpp"
#include "../Common/collision/jolt_convex_reference.hpp"
#include "collision/mesh_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_system3d.hpp"

namespace
{
	using namespace spk;
	using namespace sparkle_test::capsule_terrain;
	using sparkle_test::jolt_convex_reference::World;
	using Clock = std::chrono::steady_clock;

	constexpr float StartX = 5.5f;
	constexpr float StartY = 2.1f;
	constexpr float StartZ = 3.5f;
	constexpr float HalfX = 0.35f;
	constexpr float ExpectedX = 6.f - HalfX;
	constexpr float Delta = 0.016f;
	constexpr int Warmup = 3;
	constexpr int Samples = 20;

	// Closed convex meshes: two tips on X and a regular polygon on YZ.
	// Sparkle binds the exact triangles; Jolt cooks the exact same vertices
	// as a convex hull with zero convex radius.
	Geometry::Mesh bipyramid(int sides)
	{
		Geometry::Mesh::Builder builder;
		const auto front = builder.addVertex({HalfX, 0, 0});
		const auto back = builder.addVertex({-HalfX, 0, 0});
		std::vector<std::remove_cv_t<decltype(front)>> ring;
		ring.reserve(sides);
		for (int i = 0; i < sides; ++i)
		{
			const double angle = 2 * std::numbers::pi * i / sides;
			ring.push_back(builder.addVertex({0, static_cast<float>(0.6 * std::cos(angle)), static_cast<float>(0.35 * std::sin(angle))}));
		}
		for (int i = 0; i < sides; ++i)
		{
			builder.addTriangle(front, ring[i], ring[(i + 1) % sides]);
			builder.addTriangle(back, ring[(i + 1) % sides], ring[i]);
		}
		return std::move(builder).build();
	}

	struct Measurements
	{
		std::vector<double> samples;
		double setupMs = 0;
		double maxOverlap = 0;
		double maxGap = 0;
		double maxPositionError = 0;
		double maxTangentialError = 0;
		double maxNormalVelocity = 0;
		double staticQueryMs = 0;
		double publicationMs = 0;
		double snapshotMs = 0;

		void observe(const Vector3 &p, const Vector3 &v, float z, bool oblique)
		{
			ASSERT_TRUE(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
			ASSERT_TRUE(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z));
			const double dx = p.x - ExpectedX;
			const double dy = p.y - StartY;
			const double dz = p.z - (z + (oblique ? 10.f * Delta : 0.f));
			maxOverlap = (std::max)(maxOverlap, dx);
			maxGap = (std::max)(maxGap, -dx);
			maxPositionError = (std::max)(maxPositionError, std::sqrt(dx * dx + dy * dy + dz * dz));
			maxTangentialError = (std::max)(maxTangentialError, std::abs(dz));
			maxNormalVelocity = (std::max)(maxNormalVelocity, std::abs(static_cast<double>(v.x)));
			// Broad safety guard, not a claim of equivalent physical response.
			// Report stricter errors separately rather than hiding differences.
		}

		void print(const char *backend, int sides, int count, bool oblique)
		{
			std::sort(samples.begin(), samples.end());
			ASSERT_EQ(samples.size(), static_cast<std::size_t>(Samples));
			EXPECT_LE(maxGap, 0.1);
			EXPECT_LE(maxOverlap, 0.1);
			std::cout << "[Convex mesh comparison] backend=" << backend << " motion=" << (oblique ? "oblique" : "frontal")
					  << " triangles=" << sides * 2 << " objects=" << count << " setup_ms=" << setupMs
					  << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
					  << " median_ms=" << (samples[9] + samples[10]) / 2 << " p95_ms=" << samples[18] << " max_ms=" << samples.back()
					  << " max_wall_overlap=" << maxOverlap << " max_wall_gap=" << maxGap << " max_position_error=" << maxPositionError
					  << " max_tangential_error=" << maxTangentialError << " max_normal_velocity=" << maxNormalVelocity
					  << " mean_static_query_ms=" << staticQueryMs / samples.size() << " mean_publication_ms=" << publicationMs / samples.size()
					  << " mean_snapshot_ms=" << snapshotMs / samples.size() << '\n';
		}
	};

	void sparkle(const Geometry::Mesh &movingMesh, const Geometry::Mesh &terrainMesh, int sides, int count, bool oblique)
	{
		const auto setup = Clock::now();
		EngineHeadless engine;
		auto &physics = engine.addSystem<PhysicsSystem3D>();
		std::vector<std::unique_ptr<Entity3D>> sources, targets;
		sources.reserve(count);
		targets.reserve(count);
		for (int i = 0; i < count; ++i)
		{
			const float z = 8.f * i;
			auto source = std::make_unique<Entity3D>("moving convex mesh");
			source->addComponent<MeshCollider>().bind(movingMesh);
			source->addComponent<PhysicsComponent3D>();
			source->transform().place({StartX, StartY, z + StartZ});
			engine.addEntity(source.get());
			sources.push_back(std::move(source));
			auto target = std::make_unique<Entity3D>("voxel terrain mesh");
			target->addComponent<MeshCollider>().bind(terrainMesh);
			target->transform().place({0, 0, z});
			engine.addEntity(target.get());
			targets.push_back(std::move(target));
		}
		Measurements result;
		result.setupMs = std::chrono::duration<double, std::milli>(Clock::now() - setup).count();
		const auto delta = std::chrono::milliseconds(16);
		for (int sample = 0; sample < Warmup + Samples; ++sample)
		{
			for (int i = 0; i < count; ++i)
			{
				sources[i]->transform().place({StartX, StartY, 8.f * i + StartZ});
				sources[i]->getComponent<PhysicsComponent3D>()->setVelocity({20, 0, oblique ? 10.f : 0.f});
			}
			UpdateContext context{delta * (sample + 1), delta};
			const auto start = Clock::now();
			engine.updateState(context);
			const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			if (sample >= Warmup)
			{
				result.samples.push_back(ms);
				result.staticQueryMs += physics.statistics().staticQueryNs / 1e6;
				result.publicationMs += physics.statistics().publicationNs / 1e6;
				result.snapshotMs += physics.statistics().snapshotNs / 1e6;
			}
			for (int i = 0; i < count; ++i)
			{
				result.observe(sources[i]->transform().position(), sources[i]->getComponent<PhysicsComponent3D>()->velocity(), 8.f * i + StartZ, oblique);
			}
		}
		result.print("Sparkle", sides, count, oblique);
	}

	void jolt(const Geometry::Mesh &movingMesh, const Geometry::Mesh &terrainMesh, int sides, int count, bool oblique)
	{
		const auto setup = Clock::now();
		World world;
		std::vector<JPH::BodyID> sources;
		sources.reserve(count);
		for (int i = 0; i < count; ++i)
		{
			const float z = 8.f * i;
			world.mesh(terrainMesh, {0, 0, z});
			sources.push_back(world.convex(movingMesh, {StartX, StartY, z + StartZ}));
		}
		world.optimize();
		Measurements result;
		result.setupMs = std::chrono::duration<double, std::milli>(Clock::now() - setup).count();
		for (int sample = 0; sample < Warmup + Samples; ++sample)
		{
			for (int i = 0; i < count; ++i)
			{
				world.reset(sources[i], {StartX, StartY, 8.f * i + StartZ}, {20, 0, oblique ? 10.f : 0.f});
			}
			const auto start = Clock::now();
			world.step(Delta);
			const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			if (sample >= Warmup)
			{
				result.samples.push_back(ms);
			}
			for (int i = 0; i < count; ++i)
			{
				result.observe(world.center(sources[i]), world.velocity(sources[i]), 8.f * i + StartZ, oblique);
			}
		}
		result.print("Jolt", sides, count, oblique);
	}
}

TEST(JoltMeshComparisonBenchmark, ClosedConvexMeshesAgainstVoxelTerrain)
{
	Terrain terrain;
	terrain.add({0, 0, 0}, Layout::Wall);
	const auto target = terrain.bake({0, 0, 0}).depthMesh();
	ASSERT_GT(target.indexCount(), 0u);
	for (const int sides : {4, 8, 16})
	{
		const auto source = bipyramid(sides);
		for (const bool oblique : {false, true})
		{
			for (const int count : {1, 100, 500, 1000, 2000})
			{
				SCOPED_TRACE(::testing::Message() << "triangles=" << sides * 2 << " oblique=" << oblique << " count=" << count);
				sparkle(source, target, sides, count, oblique);
				jolt(source, target, sides, count, oblique);
			}
		}
	}
}
