#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <memory>
#include <numeric>
#include <vector>

#include "../../../Common/collision/capsule_terrain_fixture.hpp"
#include "../../../Common/collision/mesh_fixtures.hpp"
#include "core/context/update_context.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_system3d.hpp"

namespace
{
	template <typename TCollider>
	void capsulesInVoxelChunks(const char *colliderName, bool oblique = false)
	{
		using namespace spk;
		using namespace sparkle_test::capsule_terrain;
		using Clock = std::chrono::steady_clock;
		const Geometry::Mesh capsule = sparkle_test::collision::Capsule{{}, 0.35f, 0.6f};
		for (const int count : {1, 16, 64, 100, 500, 1000, 2000})
		{
			EngineHeadless engine;
			auto &system = engine.addSystem<PhysicsSystem3D>();
			Terrain terrain;
			std::vector<std::unique_ptr<Entity3D>> players;
			const auto generationStart = Clock::now();
			for (int i = 0; i < count; ++i)
			{
				terrain.add({0, 0, i}, Layout::Wall);
			}
			terrain.attach<TCollider>(engine, PhysicsComponent3D::PhysicsMask);
			const auto setupMs = std::chrono::duration<double, std::milli>(Clock::now() - generationStart).count();
			for (int i = 0; i < count; ++i)
			{
				auto player = std::make_unique<Entity3D>("capsule");
				player->transform().place({5.5f, 2.1f, static_cast<float>(8 * i) + 3.5f});
				sparkle_test::collision::addPhysicalMesh(*player, capsule);
				player->addComponent<PhysicsComponent3D>();
				engine.addEntity(player.get());
				players.push_back(std::move(player));
			}
			std::vector<double> samples;
			std::array<double, 6> phaseTotals{};
			std::size_t maxStaticCandidates = 0;
			std::size_t maxMovingCandidates = 0;
			std::size_t maxCasts = 0;
			std::size_t maxIterations = 0;
			const auto delta = std::chrono::milliseconds(16);
			for (int sample = 0; sample < 33; ++sample)
			{
				for (int i = 0; i < count; ++i)
				{
					players[i]->transform().place({5.5f, 2.1f, static_cast<float>(8 * i) + 3.5f});
					players[i]->getComponent<PhysicsComponent3D>()->setVelocity({20, 0, oblique ? 10.0f : 0.0f});
				}
				UpdateContext context{delta * (sample + 1), delta};
				const auto start = Clock::now();
				engine.updateState(context);
				const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
				if (sample >= 3)
				{
					samples.push_back(elapsed);
					const auto &stats = system.statistics();
					const std::array phases{stats.snapshotNs, stats.staticQueryNs, stats.movingPairNs, stats.advanceResponseNs, stats.publicationNs, stats.penetrationNs};
					for (std::size_t i = 0; i < phases.size(); ++i)
					{
						phaseTotals[i] += static_cast<double>(phases[i]) / 1e6;
					}
					maxStaticCandidates = (std::max)(maxStaticCandidates, stats.staticCandidates);
					maxMovingCandidates = (std::max)(maxMovingCandidates, stats.movingPairCandidates);
					maxCasts = (std::max)(maxCasts, stats.casts);
					maxIterations = (std::max)(maxIterations, system.statistics().penetrationIterations);
				}
				for (int i = 0; i < count; ++i)
				{
					const auto &player = players[i];
					EXPECT_NEAR(player->transform().position().x, 5.65f, 1e-3f);
					EXPECT_NEAR(player->transform().position().z, static_cast<float>(8 * i) + 3.5f + (oblique ? 0.16f : 0.0f), 1e-3f);
					EXPECT_EQ(player->getComponent<spk::MeshCollider>()->penetrationCount(), 0u);
				}
			}
			for (auto &phase : phaseTotals)
			{
				phase /= samples.size();
			}
			std::sort(samples.begin(), samples.end());
			std::cout << "[Capsule voxel physics] collider=" << colliderName << " motion=" << (oblique ? "oblique" : "frontal") << " chunks=" << count << " capsules=" << count
					  << " setup_ms=" << setupMs << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
					  << " median_ms=" << (samples[14] + samples[15]) / 2 << " p95_ms=" << samples[28]
					  << " max_ms=" << samples.back() << " max_casts=" << maxCasts << " max_penetration_iterations=" << maxIterations << '\n';
			std::cout << "[Capsule voxel phases] collider=" << colliderName << " motion=" << (oblique ? "oblique" : "frontal") << " capsules=" << count
					  << " mean_snapshot_ms=" << phaseTotals[0] << " mean_static_query_ms=" << phaseTotals[1] << " mean_moving_pair_ms=" << phaseTotals[2]
					  << " mean_response_ms=" << phaseTotals[3] << " mean_publication_ms=" << phaseTotals[4] << " mean_penetration_ms=" << phaseTotals[5]
					  << " mean_other_engine_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size() - std::accumulate(phaseTotals.begin(), phaseTotals.end(), 0.0)
					  << " max_static_candidates=" << maxStaticCandidates << " max_moving_pair_candidates=" << maxMovingCandidates << '\n';
		}
	}
}

TEST(PhysicsMotionBenchmark, CapsulesInVoxelChunks)
{
	capsulesInVoxelChunks<spk::MeshCollider>("MeshCollider");
}

TEST(PhysicsMotionBenchmark, CapsulesInNativeChunkColliderBaseline)
{
	capsulesInVoxelChunks<spk::ChunkCollider>("ChunkCollider");
}

TEST(PhysicsMotionBenchmark, ObliqueCapsulesInVoxelChunks)
{
	capsulesInVoxelChunks<spk::MeshCollider>("MeshCollider", true);
}

TEST(PhysicsMotionBenchmark, ObliqueCapsulesInNativeChunkColliderBaseline)
{
	capsulesInVoxelChunks<spk::ChunkCollider>("ChunkCollider", true);
}
