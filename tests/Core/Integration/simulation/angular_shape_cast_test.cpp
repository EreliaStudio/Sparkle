#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

#include "../../../Common/collision/mesh_fixtures.hpp"
#include "simulation/collision/mesh_collider.hpp"

#include "simulation/collision/mesh_intersection.hpp"
#include "simulation/collision/spatial_query_services.hpp"
#include "simulation/entity3d.hpp"
#include "simulation/services.hpp"
#include "simulation/simulation.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;
	constexpr double Pi = std::numbers::pi_v<double>;

	// Reference for the broad, non-grazing contacts below. Sample the
	// actual faceted surfaces, then refine the first observed crossing
	// with the discrete intersection algorithm, not the angular cast.
	std::optional<double> firstSurfaceContact(Entity3D &source, Entity3D &target, const Motion &motion)
	{
		const auto &a = source.getComponent<MeshCollider>()->mesh();
		const auto &b = target.getComponent<MeshCollider>()->mesh();
		const auto initial = source.transform().modelMatrix();
		const auto obstacle = target.transform().modelMatrix();
		const auto intersectsAt = [&](double time) {
			return Geometry::intersects(a, transformAt(initial, motion, time), b, obstacle);
		};
		if (intersectsAt(0))
		{
			return 0;
		}
		constexpr int Samples = 256;
		for (int i = 1; i <= Samples; ++i)
		{
			double high = static_cast<double>(i) / Samples;
			if (!intersectsAt(high))
			{
				continue;
			}
			double low = static_cast<double>(i - 1) / Samples;
			for (int iteration = 0; iteration < 24; ++iteration)
			{
				const double middle = (low + high) / 2;
				if (intersectsAt(middle))
				{
					high = middle;
				}
				else
				{
					low = middle;
				}
			}
			return high;
		}
		return std::nullopt;
	}

	TEST(AngularShapeCastIntegrationTest, OrbitHitsBetweenIdenticalEndpointPoses)
	{
		Simulation engine;
		Entity3D source("source"), target("target");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		auto &obstacle = sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{});
		moving.bind(sparkle_test::collision::Sphere{{}, 0.5f});
		obstacle.bind(sparkle_test::collision::Sphere{{}, 0.5f});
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
		const auto expected = firstSurfaceContact(source, target, motion);
		ASSERT_TRUE(expected);
		EXPECT_NEAR(hit.geometry.time, *expected, 2e-6);
		EXPECT_NEAR(hit.geometry.distance, 0, 1e-9);
		ASSERT_TRUE(hit.geometry.witness);
		EXPECT_NEAR((hit.geometry.witness->moving - hit.geometry.witness->obstacle).length(), 0, 1e-6);
		EXPECT_EQ(source.transform().position(), Vector3(2, 0, 0));
		EXPECT_EQ(spk::services(&engine)->shapeCast->anyMotion(moving, motion), ShapeCastAnyResult::Hit);
	}

	TEST(AngularShapeCastIntegrationTest, RotatingBarHitsSphere)
	{
		Simulation engine;
		Entity3D source("bar"), target("sphere");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Box{});
		moving.bind(sparkle_test::collision::Box{{}, {4, 0.2f, 0.2f}});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{{}, 0.25f});
		target.transform().place({0, 1.5f, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.rotation = {0, 0, Pi}};
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		const auto expected = firstSurfaceContact(source, target, motion);
		ASSERT_TRUE(expected);
		EXPECT_NEAR(report.hits.front().geometry.time, *expected, 2e-6);
	}

	TEST(AngularShapeCastIntegrationTest, CombinedMotionFacetedCenteredSphere)
	{
		Simulation engine;
		Entity3D source("sphere"), target("target");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{});
		target.transform().place({5, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.translation = {10, 0, 0}, .rotation = {0, 0, 2 * Pi}};
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		const auto expected = firstSurfaceContact(source, target, motion);
		ASSERT_TRUE(expected);
		EXPECT_NEAR(report.hits.front().geometry.time, *expected, 2e-6);
		EXPECT_NEAR(report.hits.front().geometry.translation.x, 10 * (*expected), 2e-5);
	}

	// The moving sphere follows a helix. Both angular and linear displacement
	// change the first contact time; a translation-only implementation cannot hit.
	TEST(AngularShapeCastIntegrationTest, CombinedHelicalMotionFacetedFirstContact)
	{
		Simulation engine;
		Entity3D source("source"), target("target");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		auto &obstacle = sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{});
		moving.bind(sparkle_test::collision::Sphere{{}, 0.25f});
		obstacle.bind(sparkle_test::collision::Sphere{{}, 0.25f});
		source.transform().place({2, 0, 0});
		target.transform().place({0, 2, 1.5f});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.translation = {0, 0, 3}, .rotation = {0, 0, Pi}};
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		const auto &hit = report.hits.front();
		EXPECT_EQ(hit.participant.collider, &obstacle);
		const auto expected = firstSurfaceContact(source, target, motion);
		ASSERT_TRUE(expected);
		EXPECT_NEAR(hit.geometry.time, *expected, 2e-6);
		EXPECT_NEAR(hit.geometry.translation.z, 3 * (*expected), 6e-6);
		ASSERT_TRUE(hit.geometry.witness);
		EXPECT_NEAR((hit.geometry.witness->moving - hit.geometry.witness->obstacle).length(), 0, 1e-6);
		EXPECT_EQ(source.transform().position(), Vector3(2, 0, 0));
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(moving, motion.translation), ShapeCastAnyResult::Miss);
	}

	TEST(AngularShapeCastIntegrationTest, OffsetWorldPivotAndCombinedPose)
	{
		Simulation engine;
		Entity3D source("source"), target("target");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{{}, 0.25f});
		moving.bind(sparkle_test::collision::Sphere{{}, 0.25f});
		source.transform().place({3, 0, 0});
		target.transform().place({1, 2, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.rotation = {0, 0, Pi}, .pivot = {1, 0, 0}};
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		const auto expected = firstSurfaceContact(source, target, motion);
		ASSERT_TRUE(expected);
		EXPECT_NEAR(report.hits.front().geometry.time, *expected, 2e-6);
		const auto initial = Matrix4x4::translation(3, 0, 0) * Matrix4x4::scale(2, 1, 1);
		const auto pose = transformAt(initial, Motion{.translation = {0, 0, 4}, .rotation = motion.rotation, .pivot = motion.pivot}, 0.5);
		EXPECT_NEAR(pose[3][0], 1, 1e-6);
		EXPECT_NEAR(pose[3][1], 2, 1e-6);
		EXPECT_NEAR(pose[3][2], 2, 1e-6);
		EXPECT_NEAR(pose[0][0], 0, 1e-6);
		EXPECT_NEAR(pose[0][1], 2, 1e-6);
		EXPECT_EQ(transformAt(initial, motion, 0), initial);
	}

	TEST(AngularShapeCastIntegrationTest, NegativeRotationAndFilter)
	{
		Simulation engine;
		Entity3D source("source"), target("target");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{});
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
		Simulation engine;
		Entity3D source("source"), target("target");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Box{});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Box{});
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

	TEST(AngularShapeCastIntegrationTest, CombinedOrbitAndTranslationMatchIndependentDistance)
	{
		Simulation engine;
		Entity3D source("orbit"), target("target");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{});
		source.transform().place({2, 0, 0});
		target.transform().place({0, 2, 1});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.translation = {0, 0, 2}, .rotation = {0, 0, Pi}};
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		const auto expected = firstSurfaceContact(source, target, motion);
		ASSERT_TRUE(expected);
		const double time = report.hits.front().geometry.time;
		EXPECT_NEAR(time, *expected, 2e-6);
		EXPECT_NEAR(report.hits.front().geometry.translation.z, 2 * (*expected), 4e-6);
		const auto pose = transformAt(source.transform().modelMatrix(), motion, time);
		EXPECT_NEAR(pose[3][0], 2 * std::cos(Pi * time), 1e-6);
		EXPECT_NEAR(pose[3][1], 2 * std::sin(Pi * time), 1e-6);
		EXPECT_NEAR(pose[3][2], 2 * time, 1e-6);
	}

	TEST(AngularShapeCastIntegrationTest, RotatingSphereAgainstTriangleSurface)
	{
		Simulation engine;
		Entity3D source("orbit"), target("surface");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		auto &surface = target.addComponent<MeshCollider>();
		Geometry::Mesh::Builder builder;
		const auto a = builder.addVertex({-4, 1.5f, -4});
		const auto b = builder.addVertex({4, 1.5f, -4});
		const auto c = builder.addVertex({0, 1.5f, 4});
		builder.addTriangle(a, b, c);
		surface.bind(std::move(builder).build());
		source.transform().place({2, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.rotation = {0, 0, Pi}};
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		const auto expected = firstSurfaceContact(source, target, motion);
		ASSERT_TRUE(expected);
		EXPECT_NEAR(report.hits.front().geometry.time, *expected, 2e-6);
	}

	TEST(AngularShapeCastIntegrationTest, InitialOverlapAndStationaryQuery)
	{
		Simulation engine;
		Entity3D source("source"), target("target");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{});
		target.transform().place({0.5f, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto report = spk::services(&engine)->shapeCast->castMotion(moving, Motion{.rotation = {0, Pi, 0}});
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		EXPECT_EQ(report.hits.front().geometry.status, Status::InitialContact);
		EXPECT_EQ(report.hits.front().geometry.time, 0);
		EXPECT_FALSE(report.hits.front().geometry.penetrationDepth);
	}

	// The capsule's faceted end and barrel rotate while translating along Z.
	TEST(AngularShapeCastIntegrationTest, CombinedCapsuleAgainstSphereFacetedContact)
	{
		Simulation engine;
		Entity3D source("capsule"), target("sphere");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Capsule{});
		moving.bind(sparkle_test::collision::Capsule{{}, 0.2f, 1});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{{}, 0.25f});
		target.transform().place({1, 0, 1.5f});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const Motion motion{.translation = {0, 0, 3}, .rotation = {0, 0, Pi}};
		const auto service = spk::services(&engine);
		const auto report = service->shapeCast->castMotion(moving, motion);
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		const auto expected = firstSurfaceContact(source, target, motion);
		ASSERT_TRUE(expected);
		EXPECT_NEAR(report.hits.front().geometry.time, *expected, 2e-6);
		EXPECT_NEAR(report.hits.front().geometry.translation.z, 3 * (*expected), 6e-6);
		ASSERT_TRUE(report.hits.front().geometry.witness);
		EXPECT_NEAR((report.hits.front().geometry.witness->moving - report.hits.front().geometry.witness->obstacle).length(), 0, 1e-6);
		EXPECT_EQ(service->shapeCast->any(moving, motion.translation), ShapeCastAnyResult::Miss);
		EXPECT_EQ(service->shapeCast->anyMotion(moving, Motion{.rotation = motion.rotation}), ShapeCastAnyResult::Miss);
		target.transform().place({1.8f, 0, 1.5f});
		EXPECT_EQ(service->shapeCast->anyMotion(moving, motion), ShapeCastAnyResult::Miss);
	}

	TEST(AngularShapeCastIntegrationTest, CombinedMotionOrdersObstaclesByFirstContact)
	{
		Simulation engine;
		Entity3D source("source"), late("late"), early("early");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		auto &lateCollider = sparkle_test::collision::addMesh(late, sparkle_test::collision::Sphere{});
		auto &earlyCollider = sparkle_test::collision::addMesh(early, sparkle_test::collision::Sphere{});
		moving.bind(sparkle_test::collision::Sphere{{}, 0.25f});
		lateCollider.bind(sparkle_test::collision::Sphere{{}, 0.25f});
		earlyCollider.bind(sparkle_test::collision::Sphere{{}, 0.25f});
		source.transform().place({2, 0, 0});
		late.transform().place({-1.41421356f, 1.41421356f, 2.25f});
		early.transform().place({1.41421356f, 1.41421356f, 0.75f});
		engine.addEntity(&source);
		engine.addEntity(&late);
		engine.addEntity(&early);
		const Motion motion{.translation = {0, 0, 3}, .rotation = {0, 0, Pi}};
		const auto service = spk::services(&engine);
		const auto all = service->shapeCast->allMotion(moving, motion);
		ASSERT_TRUE(all.unresolved.empty());
		ASSERT_EQ(all.hits.size(), 2u);
		EXPECT_EQ(all.hits[0].participant.collider, &earlyCollider);
		EXPECT_EQ(all.hits[1].participant.collider, &lateCollider);
		const auto earlyTime = firstSurfaceContact(source, early, motion);
		const auto lateTime = firstSurfaceContact(source, late, motion);
		ASSERT_TRUE(earlyTime);
		ASSERT_TRUE(lateTime);
		EXPECT_NEAR(all.hits[0].geometry.time, *earlyTime, 2e-6);
		EXPECT_NEAR(all.hits[1].geometry.time, *lateTime, 2e-6);
		const auto nearest = service->shapeCast->castMotion(moving, motion);
		ASSERT_EQ(nearest.hits.size(), 1u);
		EXPECT_EQ(nearest.hits.front().participant.collider, &earlyCollider);
		EXPECT_EQ(service->shapeCast->anyMotion(moving, motion), ShapeCastAnyResult::Hit);
		EXPECT_EQ(moving.contactCount(), 0u);
		EXPECT_EQ(source.transform().position(), Vector3(2, 0, 0));
	}

	TEST(AngularShapeCastBenchmark, EngineQueries)
	{
		Simulation engine;
		Entity3D source("bar"), target("sphere");
		auto &moving = sparkle_test::collision::addMesh(source, sparkle_test::collision::Box{});
		moving.bind(sparkle_test::collision::Box{{}, {4, 0.2f, 0.2f}});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Sphere{{}, 0.25f});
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
			RecordProperty(motion.translation == Point{} ? "angular_ms_per_query" : "combined_ms_per_query", std::to_string(milliseconds / Count));
			EXPECT_EQ(hits, Count);
		}
	}
}
