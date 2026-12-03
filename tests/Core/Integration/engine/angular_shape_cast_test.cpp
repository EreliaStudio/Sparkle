#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <numbers>

#include "collision/box_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;
	constexpr double Pi = std::numbers::pi_v<double>;

	TEST(AngularShapeCastIntegrationTest, OrbitHitsBetweenIdenticalEndpointPoses)
	{
		EngineHeadless engine;
		Entity3D source("source"), target("target");
		auto &moving = source.addComponent<SphereCollider>();
		auto &obstacle = target.addComponent<SphereCollider>();
		moving.setRadius(0.5f);
		obstacle.setRadius(0.5f);
		source.transform().place({2, 0, 0});
		target.transform().place({0, 2, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.rotation = {0, 0, 2 * Pi}};
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		const auto &hit = report.hits.front();
		EXPECT_EQ(hit.participant.collider, &obstacle);
		const double expected = (Pi / 2 - 2 * std::asin(0.25)) / (2 * Pi);
		EXPECT_NEAR(hit.geometry.time, expected, 1e-6);
		EXPECT_NEAR(hit.geometry.distance, 0, 1e-9);
		ASSERT_TRUE(hit.geometry.witness);
		EXPECT_NEAR((hit.geometry.witness->moving - hit.geometry.witness->obstacle).length(), 0, 1e-6);
		EXPECT_EQ(source.transform().position(), Vector3(2, 0, 0));
		EXPECT_EQ(spk::services(&engine)->shapeCast->anyMotion(moving, motion), ShapeCastAnyResult::Hit);
	}

	TEST(AngularShapeCastIntegrationTest, RotatingBarHitsSphere)
	{
		EngineHeadless engine;
		Entity3D source("bar"), target("sphere");
		auto &moving = source.addComponent<BoxCollider>();
		moving.setSize({4, 0.2f, 0.2f});
		target.addComponent<SphereCollider>().setRadius(0.25f);
		target.transform().place({0, 1.5f, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, Motion{.rotation = {0, 0, Pi}});
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		EXPECT_NEAR(report.hits.front().geometry.time, std::acos(0.35 / 1.5) / Pi, 2e-6);
	}

	TEST(AngularShapeCastIntegrationTest, CombinedMotionAnalyticCenteredSphere)
	{
		EngineHeadless engine;
		Entity3D source("sphere"), target("target");
		auto &moving = source.addComponent<SphereCollider>();
		target.addComponent<SphereCollider>();
		target.transform().place({5, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.translation = {10, 0, 0}, .rotation = {0, 0, 2 * Pi}};
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		EXPECT_NEAR(report.hits.front().geometry.time, 0.4, 1e-6);
		EXPECT_NEAR(report.hits.front().geometry.translation.x, 4, 1e-5);
	}

	TEST(AngularShapeCastIntegrationTest, NegativeRotationAndFilter)
	{
		EngineHeadless engine;
		Entity3D source("source"), target("target");
		auto &moving = source.addComponent<SphereCollider>();
		target.addComponent<SphereCollider>();
		source.transform().place({2, 0, 0});
		target.transform().place({0, 2, 0});
		source.setLayers({"angular-source"});
		target.setLayers({"angular-target"});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion miss{.rotation = {0, 0, -Pi / 2}};
		EXPECT_EQ(spk::services(&engine)->shapeCast->anyMotion(moving, miss), ShapeCastAnyResult::Miss);
		const Motion hit{.rotation = {0, 0, Pi / 2}};
		Geometry::BVH::Filter filter;
		filter.layers = source.layerMask();
		EXPECT_EQ(spk::services(&engine)->shapeCast->anyMotion(moving, hit, filter), ShapeCastAnyResult::Miss);
		filter.layers = target.layerMask();
		EXPECT_EQ(spk::services(&engine)->shapeCast->anyMotion(moving, hit, filter), ShapeCastAnyResult::Hit);
		target.deactivate();
		EXPECT_EQ(spk::services(&engine)->shapeCast->anyMotion(moving, hit), ShapeCastAnyResult::Miss);
	}

	TEST(AngularShapeCastIntegrationTest, ZeroRotationMatchesLinearService)
	{
		EngineHeadless engine;
		Entity3D source("source"), target("target");
		auto &moving = source.addComponent<BoxCollider>();
		target.addComponent<BoxCollider>();
		target.transform().place({5, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Point displacement{10, 0, 0};
		const auto a = spk::services(&engine)->shapeCast->cast(moving, displacement);
		const auto b = spk::services(&engine)->shapeCast->castMotion(moving, Motion{.translation = displacement});
		ASSERT_EQ(a.hits.size(), 1u);
		ASSERT_EQ(b.hits.size(), 1u);
		EXPECT_EQ(a.hits.front().geometry.time, b.hits.front().geometry.time);
	}

	TEST(AngularShapeCastBenchmark, EngineQueries)
	{
		EngineHeadless engine;
		Entity3D source("bar"), target("sphere");
		auto &moving = source.addComponent<BoxCollider>();
		moving.setSize({4, 0.2f, 0.2f});
		target.addComponent<SphereCollider>().setRadius(0.25f);
		target.transform().place({0, 1.5f, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto services = spk::services(&engine);
		for (const Motion &motion : {Motion{.rotation = {0, 0, Pi}}, Motion{.translation = {0.1, 0, 0}, .rotation = {0, 0, Pi}}})
		{
			constexpr int Count = 1000;
			int hits = 0;
			const auto start = std::chrono::steady_clock::now();
			for (int i = 0; i < Count; ++i)
			{
				hits += services->shapeCast->anyMotion(moving, motion) == ShapeCastAnyResult::Hit ? 1 : 0;
			}
			const double milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
			RecordProperty(motion.translation == Point{} ? "angular_ms_per_query" : "combined_ms_per_query", milliseconds / Count);
			EXPECT_EQ(hits, Count);
		}
	}
}
