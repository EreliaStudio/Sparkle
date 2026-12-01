#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <vector>

#include "collision/box_collider.hpp"
#include "collision/collision_system.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"
#include "geometry/triangle_mesh_index.hpp"
#include "motion/character_motor.hpp"

namespace
{
	using Clock = std::chrono::steady_clock;

	double micros(Clock::duration duration)
	{
		return std::chrono::duration<double, std::micro>(duration).count();
	}

	void report(const char *label, std::vector<double> samples)
	{
		std::sort(samples.begin(), samples.end());
		double sum = 0.0;
		for (const auto value : samples)
		{
			sum += value;
		}
		std::cout << label << " mean_us=" << sum / samples.size() << " p50_us=" << samples[samples.size() / 2] << " p95_us=" << samples[(samples.size() - 1) * 95 / 100] << '\n';
	}
}

TEST(CollisionBenchmark, FlatSceneRaycastScaling)
{
	for (const std::size_t count : {1000u, 10000u, 50000u})
	{
		spk::EngineHeadless engine;
		std::vector<std::unique_ptr<spk::Entity3D>> objects;
		objects.reserve(count);
		for (std::size_t i = 0; i < count; ++i)
		{
			auto entity = std::make_unique<spk::Entity3D>("Target");
			engine.addEntity(entity.get());
			entity->transform().place({static_cast<float>(i % 256) * 3, 0, static_cast<float>(i / 256) * 3});
			(void)entity->addBehaviour<spk::SphereCollider>();
			objects.push_back(std::move(entity));
		}
		auto &collision = engine.addSystem<spk::CollisionSystem>();
		for (const auto policy : {spk::CollisionSystem::IndexPolicy::Linear, spk::CollisionSystem::IndexPolicy::Indexed})
		{
			const auto start = Clock::now();
			const auto scene = collision.capture(policy);
			std::cout << "scene=" << count << " indexed=" << scene.indexed() << " capture_us=" << micros(Clock::now() - start) << " index_bytes=" << scene.sceneIndexBytes() << '\n';
			ASSERT_EQ(scene.size(), count);
			std::vector<double> samples;
			for (std::size_t i = 0; i < 128; ++i)
			{
				const auto tick = Clock::now();
				const auto result = scene.raycast(spk::Geometry::Ray({static_cast<double>(i) * 3, 2, 0}, {0, -1, 0}, 4));
				samples.push_back(micros(Clock::now() - tick));
				ASSERT_TRUE(result.hit);
				EXPECT_NEAR(result.hit->intersection.distance, 1.5, 1e-12);
			}
			report(scene.indexed() ? "scene BVH raycast" : "flat raycast", std::move(samples));
		}
	}
}

TEST(CollisionBenchmark, MeshIndexComparedWithExhaustiveReference)
{
	spk::TriangleMesh::Builder builder;
	for (std::uint32_t i = 0; i < 4096; ++i)
	{
		const auto x = static_cast<float>(i % 64) * 2;
		const auto z = static_cast<float>(i / 64) * 2;
		(void)builder.addVertex({x, 0, z});
		(void)builder.addVertex({x + 1, 0, z});
		(void)builder.addVertex({x, 0, z + 1});
		builder.addTriangle(i * 3, i * 3 + 1, i * 3 + 2);
	}
	const auto mesh = std::move(builder).build();
	const auto start = Clock::now();
	const spk::Geometry::TriangleMeshIndex index(mesh);
	std::cout << "mesh cook_us=" << micros(Clock::now() - start) << " index_bytes=" << index.allocatedBytes() << '\n';
	std::vector<double> indexed;
	std::vector<double> exhaustive;
	std::size_t visited = 0;
	std::size_t tested = 0;
	for (std::size_t i = 0; i < 128; ++i)
	{
		const spk::Geometry::Ray ray({static_cast<double>(i % 64) * 2 + 0.25, 2, static_cast<double>(i / 64) * 2 + 0.25}, {0, -1, 0}, 4);
		auto tick = Clock::now();
		const auto hit = index.raycast(ray);
		indexed.push_back(micros(Clock::now() - tick));
		visited += hit.visitedNodes;
		tested += hit.testedTriangles;
		std::optional<std::size_t> reference;
		tick = Clock::now();
		for (std::size_t t = 0; t < index.triangleCount(); ++t)
		{
			const auto candidate = spk::Geometry::RayIntersectionAlgorithm::intersect(ray, index.triangle(t));
			if (candidate.status == spk::Geometry::RayIntersection::Status::Hit)
			{
				reference = t;
			}
		}
		exhaustive.push_back(micros(Clock::now() - tick));
		ASSERT_TRUE(reference);
		EXPECT_EQ(hit.triangle, reference);
	}
	std::cout << "visited_nodes=" << visited << " tested_triangles=" << tested << '\n';
	report("mesh BVH", std::move(indexed));
	report("mesh exhaustive", std::move(exhaustive));
}

TEST(CollisionBenchmark, IndependentCharacterMotorBatchScaling)
{
	spk::EngineHeadless engine;
	spk::Entity3D floor("Floor");
	engine.addEntity(&floor);
	floor.transform().place({0, -0.5f, 0});
	floor.addBehaviour<spk::BoxCollider>().setHalfExtents({256, 0.5f, 256});
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto scene = collision.capture();
	for (const std::size_t count : {64u, 256u, 1024u})
	{
		std::vector<double> samples;
		for (std::size_t tick = 0; tick < 32; ++tick)
		{
			const auto start = Clock::now();
			for (std::size_t i = 0; i < count; ++i)
			{
				const double x = static_cast<double>(i % 32) * 2;
				const double z = static_cast<double>(i / 32) * 2;
				const spk::Geometry::Capsule capsule{{{x, 0.3001, z}, {x, 1.5001, z}}, 0.3};
				const auto result = spk::CharacterMotor::step(scene, capsule, {}, {{1, 0, 0}, false}, {0, true}, 1.0 / 60.0);
				ASSERT_EQ(result.status, spk::CharacterMotor::Status::Complete);
				ASSERT_TRUE(result.state.grounded);
			}
			samples.push_back(micros(Clock::now() - start));
		}
		std::cout << "independent_motors=" << count << '\n';
		report("motor batch", std::move(samples));
	}
}
