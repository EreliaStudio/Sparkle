#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <numeric>
#include <vector>

#include "../../../../tests/common/collision/mesh_fixtures.hpp"
#include "../../../../tests/common/collision/shape_cast_voxel_fixture.hpp"
#include "core/geometry/primitive_mesh.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/collision/model_3d_collider.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"

namespace
{
	using Clock = std::chrono::steady_clock;

	double micros(Clock::time_point start)
	{
		return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
	}

	void reportDistribution(std::vector<double> samples, const char *scenario)
	{
		std::sort(samples.begin(), samples.end());
		const auto mean = std::accumulate(samples.begin(), samples.end(), 0.0) / samples.size();
		const auto p95 = samples[(samples.size() - 1) * 95 / 100];
		const auto p99 = samples[(samples.size() - 1) * 99 / 100];
		std::cout << "[Shape cast latency] scenario=" << scenario << " mean_us=" << mean << " p95_us=" << p95 << " p99_us=" << p99 << " max_us=" << samples.back() << " mean_ms=" << mean / 1000 << " p95_ms=" << p95 / 1000 << '\n';
	}

	void measureScene(int count, bool dense)
	{
		spk::Simulation engine;
		const auto shapeCastService = spk::services(&engine)->shapeCast;
		std::vector<std::unique_ptr<spk::Entity3D>> objects;
		objects.reserve(count);
		const auto start = Clock::now();
		for (int i = 0; i < count; ++i)
		{
			auto object = std::make_unique<spk::Entity3D>("cast target");
			sparkle_test::collision::addMesh(*object, sparkle_test::collision::Box{});
			object->setLayers({i % 2 == 0 ? "benchmark-cast-target" : "benchmark-cast-other"});
			object->setTags({i % 2 == 0 ? "benchmark-cast-tag" : "benchmark-cast-other-tag"});
			object->transform().place(dense ? spk::Vector3{2.0f * (i + 1), 0, 0} : spk::Vector3{5, 2.0f * (i % 100), 2.0f * (i / 100)});
			engine.addEntity(object.get());
			objects.push_back(std::move(object));
		}
		const double construction = micros(start);
		spk::Entity3D source("cast source");
		auto &shape = sparkle_test::collision::addMesh(source, sparkle_test::collision::Box{});
		engine.addEntity(&source);
		const spk::ShapeCasting::Point motion{dense ? 2.0 * count + 1 : 10.0, 0, 0};
		const int queries = dense ? 10 : 200;
		for (int mode = 0; mode < 3; ++mode)
		{
			const auto queryStart = Clock::now();
			std::size_t checksum = 0;
			for (int i = 0; i < queries; ++i)
			{
				source.transform().place(dense ? spk::Vector3{} : spk::Vector3{0, 2.0f * (i % 100), 2.0f * (i / 100)});
				if (mode == 0)
				{
					const auto report = shapeCastService->cast(shape, motion);
					ASSERT_TRUE(report.unresolved.empty());
					checksum += report.hits.size();
				}
				else if (mode == 1)
				{
					checksum += shapeCastService->any(shape, motion) == spk::ShapeCastAnyResult::Hit;
				}
				else
				{
					const auto report = shapeCastService->all(shape, motion);
					ASSERT_TRUE(report.unresolved.empty());
					checksum += report.hits.size();
				}
			}
			const double query = micros(queryStart) / queries;
			std::cout << "[Shape cast scene] targets=" << count << " dense=" << dense << " mode=" << mode << " construction_us=" << construction << " edit_and_query_us=" << query << " edit_and_query_ms=" << query / 1000 << " checksum=" << checksum << '\n';
			EXPECT_EQ(checksum, static_cast<std::size_t>(queries) * (dense && mode == 2 ? count : 1));
#ifdef NDEBUG
			// Provisional CI regression ceilings, with headroom for runner variance.
			const double budget = !dense ? 25 : (mode == 2 ? 10000 : (mode == 0 ? 2000 : 25));
			EXPECT_LT(query, budget);
#endif
		}
		if (!dense)
		{
			spk::Geometry::BVH::Filter filter;
			filter.layers = objects.front()->layerMask();
			filter.tags = objects.front()->tagMask();
			std::vector<double> latencies;
			latencies.reserve(queries);
			std::size_t hits = 0;
			for (int i = 0; i < queries; ++i)
			{
				source.transform().place({0, 2.0f * (i % 100), 2.0f * (i / 100)});
				const auto startQuery = Clock::now();
				const auto result = shapeCastService->cast(shape, motion, filter);
				latencies.push_back(micros(startQuery));
				ASSERT_TRUE(result.unresolved.empty());
				hits += result.hits.size();
			}
			EXPECT_EQ(hits, static_cast<std::size_t>(queries / 2));
			std::cout << "[Shape cast filtered] targets=" << count << '\n';
			reportDistribution(std::move(latencies), "filtered sparse");
		}
	}
}

TEST(ShapeCastBenchmark, SparseSceneScaling)
{
	for (const int count : {1000, 10000, 100000})
	{
		measureScene(count, false);
	}
}

TEST(ShapeCastBenchmark, DenseTrajectory)
{
	measureScene(1000, true);
}

TEST(ShapeCastBenchmark, TriangleMeshScaling)
{
	for (const int triangles : {1000, 10000, 100000})
	{
		const auto buildStart = Clock::now();
		spk::Geometry::Mesh::Builder builder;
		builder.reserve(3 * triangles, 3 * triangles);
		for (int i = 0; i < triangles; ++i)
		{
			const float x = 3.0f * (i % 1000), y = 3.0f * (i / 1000);
			const auto a = builder.addVertex({x, y, -5});
			const auto b = builder.addVertex({x + 1, y, -5});
			const auto c = builder.addVertex({x, y + 1, -5});
			builder.addTriangle(a, b, c);
		}
		const auto mesh = std::move(builder).build();
		const double build = micros(buildStart);
		spk::Simulation engine;
		const auto shapeCastService = spk::services(&engine)->shapeCast;
		spk::Entity3D entity("mesh");
		auto &collider = entity.addComponent<spk::MeshCollider>();
		const auto prepareStart = Clock::now();
		collider.bind(mesh);
		engine.addEntity(&entity);
		const double prepare = micros(prepareStart);
		spk::Entity3D source("sphere probe");
		auto &sphere = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		sphere.bind(sparkle_test::collision::Sphere{{}, 0.1f});
		engine.addEntity(&source);
		const auto queryStart = Clock::now();
		for (int i = 0; i < 200; ++i)
		{
			const int index = (i * 97) % triangles;
			source.transform().place({3.0f * (index % 1000) + 0.25f, 3.0f * (index / 1000) + 0.25f, 0});
			const auto hit = shapeCastService->cast(sphere, {0, 0, -10});
			ASSERT_TRUE(hit.unresolved.empty());
			ASSERT_EQ(hit.hits.size(), 1u);
			EXPECT_NEAR(hit.hits[0].geometry.distance, 4.9, 1e-5);
		}
		const double query = micros(queryStart) / 200;
		std::cout << "[Shape cast mesh] triangles=" << triangles << " mesh_us=" << build << " preparation_us=" << prepare << " edit_and_query_us=" << query << " edit_and_query_ms=" << query / 1000 << '\n';
#ifdef NDEBUG
		EXPECT_LT(query, 1500);
#endif
	}
}

TEST(ShapeCastBenchmark, InitialSurfaceIntersection)
{
	const sparkle_test::collision::Box a{{}, {2, 2, 2}}, b{{1.5f, 0, 0}, {2, 2, 2}};
	const auto identity = spk::Matrix4x4::identity();
	const auto start = Clock::now();
	for (int i = 0; i < 1000; ++i)
	{
		const auto result = spk::ShapeCasting::cast(a, identity, b, identity, {});
		ASSERT_EQ(result.status, spk::ShapeCasting::Status::InitialContact);
		EXPECT_FALSE(result.penetrationDepth);
	}
	std::cout << "[Shape cast EPA] query_us=" << micros(start) / 1000 << '\n';
}

TEST(ShapeCastBenchmark, MeshMeshScaling)
{
	spk::Geometry::Mesh::Builder sourceBuilder;
	const auto a = sourceBuilder.addVertex({0.1f, 0.1f, 0});
	const auto b = sourceBuilder.addVertex({0.5f, 0.1f, 0});
	const auto c = sourceBuilder.addVertex({0.1f, 0.5f, 0});
	sourceBuilder.addTriangle(a, b, c);
	const auto source = std::move(sourceBuilder).build();
	for (const int count : {1000, 10000, 100000})
	{
		SCOPED_TRACE(count);
		spk::Geometry::Mesh::Builder builder;
		builder.reserve(3 * count, 3 * count);
		for (int i = 0; i < count; ++i)
		{
			const float x = 3.0f * (i % 1000), y = 3.0f * (i / 1000);
			const auto first = builder.addVertex({x, y, -5});
			const auto second = builder.addVertex({x + 1, y, -5});
			const auto third = builder.addVertex({x, y + 1, -5});
			builder.addTriangle(first, second, third);
		}
		const auto target = std::move(builder).build();
		spk::Simulation engine;
		const auto shapeCastService = spk::services(&engine)->shapeCast;
		spk::Entity3D entity("mesh target");
		auto &collider = entity.addComponent<spk::MeshCollider>();
		collider.bind(target);
		engine.addEntity(&entity);
		spk::Entity3D sourceEntity("mesh probe");
		auto &moving = sourceEntity.addComponent<spk::MeshCollider>();
		moving.bind(source);
		engine.addEntity(&sourceEntity);
		const auto start = Clock::now();
		for (int i = 0; i < 200; ++i)
		{
			const int index = (i * 97) % count;
			sourceEntity.transform().place({3.0f * (index % 1000), 3.0f * (index / 1000), 0});
			const auto report = shapeCastService->cast(moving, {0, 0, -10});
			ASSERT_TRUE(report.unresolved.empty());
			ASSERT_EQ(report.hits.size(), 1u);
			EXPECT_NEAR(report.hits.front().geometry.time, 0.5, 1e-9);
		}
		const double query = micros(start) / 200;
		const auto geometryBytes = target.vertices().size() * sizeof(spk::Vector3) + target.indices().size() * sizeof(target.indices()[0]);
		std::cout << "[Shape cast mesh pair] triangles=" << count << " edit_and_query_us=" << query << " edit_and_query_ms=" << query / 1000 << " geometry_payload_bytes=" << geometryBytes << '\n';
#ifdef NDEBUG
		EXPECT_LT(query, 2000);
#endif
	}
}

TEST(ShapeCastBenchmark, DenseMeshPairCandidates)
{
	spk::Geometry::Mesh::Builder builder;
	for (int i = 0; i < 128; ++i)
	{
		const float x = 1.0f + i * 0.0625f;
		const auto a = builder.addVertex({x, -2, -2});
		const auto b = builder.addVertex({x, 2, -2});
		const auto c = builder.addVertex({x, 0, 2});
		builder.addTriangle(a, b, c);
	}
	const auto mesh = std::move(builder).build();
	spk::Geometry::Mesh::Builder probeBuilder;
	const auto a = probeBuilder.addVertex({0, -0.5f, -0.5f});
	const auto b = probeBuilder.addVertex({0, 0.5f, -0.5f});
	const auto c = probeBuilder.addVertex({0, 0, 0.5f});
	probeBuilder.addTriangle(a, b, c);
	const auto probe = std::move(probeBuilder).build();
	spk::Simulation engine;
	const auto shapeCastService = spk::services(&engine)->shapeCast;
	spk::Entity3D entity("dense triangles");
	entity.addComponent<spk::MeshCollider>().bind(mesh);
	engine.addEntity(&entity);
	spk::Entity3D source("dense mesh probe");
	auto &moving = source.addComponent<spk::MeshCollider>();
	moving.bind(probe);
	engine.addEntity(&source);
	std::vector<double> latencies;
	latencies.reserve(200);
	for (int i = 0; i < 200; ++i)
	{
		const auto start = Clock::now();
		const auto hit = shapeCastService->cast(moving, {10, 0, 0});
		latencies.push_back(micros(start));
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_NEAR(hit.hits.front().geometry.distance, 1, 1e-8);
	}
	reportDistribution(std::move(latencies), "dense mesh pair");
}

TEST(ShapeCastBenchmark, LargeMovingComposite)
{
	spk::Model3D::Blueprint::Builder builder;
	auto &root = builder.setRoot<spk::Model3D::Blueprint::Element>("root");
	constexpr int count = 64;
	for (int i = 0; i < count; ++i)
	{
		root.addCollisionGeometry(spk::Geometry::Primitives::box({-2.0f * i, 0, 0}, {1, 1, 1}));
	}
	spk::Model3D::ObjectBase model(builder.build());
	spk::Simulation engine;
	const auto shapeCastService = spk::services(&engine)->shapeCast;
	spk::Entity3D source("composite"), target("target");
	auto &collider = source.addComponent<spk::Model3DCollider>();
	collider.bind(&model);
	sparkle_test::collision::addMesh(target, sparkle_test::collision::Box{});
	target.transform().place({5, 0, 0});
	engine.addEntity(&source);
	engine.addEntity(&target);
	std::vector<double> latencies;
	latencies.reserve(100);
	for (int i = 0; i < 100; ++i)
	{
		const auto start = Clock::now();
		const auto hit = shapeCastService->all(collider, {140, 0, 0});
		latencies.push_back(micros(start));
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), static_cast<std::size_t>(count));
		EXPECT_NEAR(hit.hits.front().geometry.distance, 4, 1e-6);
	}
	reportDistribution(std::move(latencies), "moving composite");
}

TEST(ShapeCastBenchmark, ArticulatedPoseQueries)
{
	spk::Model3D::Blueprint::Builder builder;
	auto &root = builder.setRoot<spk::Model3D::Blueprint::Element>("root");
	root.addAttachmentPoint("joint", {});
	auto &arm = root.attach<spk::Model3D::Blueprint::Element>("joint", "arm");
	arm.addCollisionGeometry(spk::Geometry::Primitives::box({0, -1, 0}, {0.4f, 0.4f, 0.4f}));
	spk::Model3D::ObjectBase model(builder.build());
	spk::Simulation engine;
	const auto shapeCastService = spk::services(&engine)->shapeCast;
	spk::Entity3D entity("articulated");
	entity.addComponent<spk::Model3DCollider>().bind(&model);
	engine.addEntity(&entity);
	spk::Entity3D source("articulated probe");
	auto &sphere = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
	sphere.bind(sparkle_test::collision::Sphere{{}, 0.1f});
	source.transform().place({1, 0, 3});
	engine.addEntity(&source);
	std::vector<double> latencies;
	latencies.reserve(200);
	for (int i = 0; i < 200; ++i)
	{
		const bool raised = i % 2 == 0;
		model.attachment("root", "joint").setRotation(spk::Vector3{0, 0, raised ? 90.0f : 0.0f});
		const auto start = Clock::now();
		const auto result = shapeCastService->any(sphere, {0, 0, -6});
		latencies.push_back(micros(start));
		EXPECT_EQ(result, raised ? spk::ShapeCastAnyResult::Hit : spk::ShapeCastAnyResult::Miss);
	}
	reportDistribution(std::move(latencies), "articulated poses");
}

TEST(ShapeCastBenchmark, RepeatedVoxelTerrainCasts)
{
	const auto voxel = sparkle_test::shape_cast::voxelOpening();
	spk::Simulation engine;
	const auto shapeCastService = spk::services(&engine)->shapeCast;
	spk::Entity3D terrain("terrain");
	terrain.addComponent<spk::MeshCollider>().bind(voxel.depthMesh());
	engine.addEntity(&terrain);
	spk::Entity3D source("terrain probe");
	auto &box = sparkle_test::collision::addMesh(source, sparkle_test::collision::Box{});
	box.bind(sparkle_test::collision::Box{{}, {0.5f, 0.5f, 0.5f}});
	engine.addEntity(&source);
	std::vector<double> latencies;
	latencies.reserve(1000);
	for (int i = 0; i < 1000; ++i)
	{
		const bool hit = i % 2 == 0;
		source.transform().place({-3, hit ? 0.5f : 2.0f, 0.5f});
		const auto start = Clock::now();
		const auto result = shapeCastService->any(box, {6, 0, 0});
		latencies.push_back(micros(start));
		EXPECT_EQ(result, hit ? spk::ShapeCastAnyResult::Hit : spk::ShapeCastAnyResult::Miss);
	}
	reportDistribution(std::move(latencies), "voxel terrain");
}
