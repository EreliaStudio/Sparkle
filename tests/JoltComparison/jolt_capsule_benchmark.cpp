#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numeric>
#include <vector>

#include "../../../Common/collision/jolt_reference.hpp"

namespace
{
    using namespace sparkle_test::capsule_terrain;
    using sparkle_test::jolt_reference::World;
    using Clock = std::chrono::steady_clock;

    void runJolt(bool oblique)
    {
        for (const int count : {1, 16, 64, 100, 500, 1000, 2000})
        {
            World world;
            Terrain terrain;
            std::vector<JPH::BodyID> players;
            const auto setupStart = Clock::now();
            for (int i = 0; i < count; ++i)
                terrain.add({0, 0, i}, Layout::Wall);
            for (int i = 0; i < count; ++i)
                world.mesh(terrain.bake({0, 0, i}).depthMesh(), {0, 0, static_cast<float>(8 * i)});
            const auto terrainMs = std::chrono::duration<double, std::milli>(Clock::now() - setupStart).count();
            for (int i = 0; i < count; ++i)
                players.push_back(world.capsule({5.5f, 2.1f, 8.f * i + 3.5f}, 0.35f, 0.6f));
            world.optimize();
            const auto totalSetupMs = std::chrono::duration<double, std::milli>(Clock::now() - setupStart).count();

            std::vector<double> samples;
            double maxPositionError = 0;
            double maxWallOverlap = 0;
            for (int sample = 0; sample < 33; ++sample)
            {
                for (int i = 0; i < count; ++i)
                    world.reset(players[i], {5.5f, 2.1f, 8.f * i + 3.5f}, {20, 0, oblique ? 10.f : 0.f});
                const auto start = Clock::now();
                world.step(0.016f);
                const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
                if (sample >= 3)
                    samples.push_back(ms);
                for (int i = 0; i < count; ++i)
                {
                    const auto p = world.center(players[i]);
                    ASSERT_TRUE(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
                    // Jolt intentionally has a different contact slop and solver.
                    maxWallOverlap = (std::max)(maxWallOverlap, static_cast<double>(p.x - 5.65f));
                    const double dx = p.x - 5.65f;
                    const double dy = p.y - 2.1f;
                    const double dz = p.z - (8.f * i + 3.5f + (oblique ? 0.16f : 0.f));
                    maxPositionError = (std::max)(maxPositionError, std::sqrt(dx * dx + dy * dy + dz * dz));
                }
            }
            std::sort(samples.begin(), samples.end());
            std::cout << "[Capsule voxel physics] collider=Jolt-5.3.0-single-thread motion=" << (oblique ? "oblique" : "frontal")
                      << " chunks=" << count << " capsules=" << count << " setup_ms=" << terrainMs
                      << " total_setup_ms=" << totalSetupMs
                      << " mean_ms=" << std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size()
                      << " median_ms=" << (samples[14] + samples[15]) / 2 << " p95_ms=" << samples[28]
                      << " max_ms=" << samples.back() << " max_position_error=" << maxPositionError
                      << " max_wall_overlap=" << maxWallOverlap << '\n';
            EXPECT_LT(maxWallOverlap, 0.10);
        }
    }
}

TEST(JoltComparisonBenchmark, FrontalCapsulesInVoxelChunks)
{
    runJolt(false);
}

TEST(JoltComparisonBenchmark, ObliqueCapsulesInVoxelChunks)
{
    runJolt(true);
}

TEST(JoltComparisonBenchmark, SharedMotionCases)
{
    for (const auto &motion : motionCases)
    {
        SCOPED_TRACE(motion.name);
        World world;
        Terrain terrain;
        terrain.add({0, 0, 0}, motion.layout);
        if (motion.adjacentChunk)
            terrain.add({1, 0, 0}, motion.layout);
        for (int i = 0; i < (motion.adjacentChunk ? 2 : 1); ++i)
            world.mesh(terrain.bake({i, 0, 0}).depthMesh(), {8.f * i, 0, 0});
        const auto id = world.capsule(motion.start, motion.radius, motion.halfSegmentLength);
        world.optimize();
        world.reset(id, motion.start, motion.velocity);
        for (int tick = 0; tick < 41; ++tick)
            world.step(0.05f);
        const auto p = world.center(id);
        const auto v = world.velocity(id);
        ASSERT_TRUE(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        const auto expected = motion.expectedPosition;
        const double dx = p.x - expected.x, dy = p.y - expected.y, dz = p.z - expected.z;
        std::cout << "[Jolt motion comparison] case=" << motion.name << " final_position=" << p.x << ',' << p.y << ',' << p.z
                  << " final_velocity=" << v.x << ',' << v.y << ',' << v.z
                  << " expected_sparkle_position=" << expected.x << ',' << expected.y << ',' << expected.z
                  << " position_error=" << std::sqrt(dx * dx + dy * dy + dz * dz) << '\n';
    }
}
