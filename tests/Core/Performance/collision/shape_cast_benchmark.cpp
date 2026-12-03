#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
#include <memory>
#include <vector>

#include "collision/box_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"

namespace
{
	using Clock = std::chrono::steady_clock;

	double micros(Clock::time_point start)
	{
		return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
	}

	void measureScene(int count, bool dense)
	{
		spk::EngineHeadless engine;
		std::vector<std::unique_ptr<spk::Entity3D>> objects;
		objects.reserve(count);
		const auto start = Clock::now();
		for (int i = 0; i < count; ++i)
		{
			auto object = std::make_unique<spk::Entity3D>("cast target");
			object->addComponent<spk::BoxCollider>();
			object->transform().place(dense ? spk::Vector3{2.0f * (i + 1), 0, 0} : spk::Vector3{5, 2.0f * (i % 100), 2.0f * (i / 100)});
			engine.addEntity(object.get());
			objects.push_back(std::move(object));
		}
		const double construction = micros(start);
		const spk::CollisionGeometry::Box shape{};
		const auto identity = spk::Matrix4x4::identity();
		const spk::ShapeCasting::Point motion{dense ? 2.0 * count + 1 : 10.0, 0, 0};
		const int queries = dense ? 10 : 200;
		for (int mode = 0; mode < 3; ++mode)
		{
			const auto queryStart = Clock::now();
			std::size_t checksum = 0;
			for (int i = 0; i < queries; ++i)
			{
				const auto transform = dense ? identity : spk::Matrix4x4::translation(0, 2.0f * (i % 100), 2.0f * (i / 100));
				if (mode == 0)
				{
					const auto report = engine.shapeCast(shape, transform, motion);
					ASSERT_TRUE(report.unresolved.empty());
					checksum += report.hits.size();
				}
				else if (mode == 1)
				{
					checksum += engine.shapeCastAny(shape, transform, motion) == spk::ShapeCastAnyResult::Hit;
				}
				else
				{
					const auto report = engine.shapeCastAll(shape, transform, motion);
					ASSERT_TRUE(report.unresolved.empty());
					checksum += report.hits.size();
				}
			}
			const double query = micros(queryStart) / queries;
			std::cout << "[Shape cast scene] leaves=" << count << " dense=" << dense << " mode=" << mode << " construction_us=" << construction << " query_us=" << query << " checksum=" << checksum << '\n';
			EXPECT_EQ(checksum, static_cast<std::size_t>(queries) * (dense && mode == 2 ? count : 1));
#ifdef NDEBUG
			// Provisional CI regression ceilings, with headroom for runner variance.
			const double budget = !dense ? 25 : (mode == 2 ? 10000 : (mode == 0 ? 2000 : 25));
			EXPECT_LT(query, budget);
#endif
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
		spk::EngineHeadless engine;
		spk::Entity3D entity("mesh");
		auto &collider = entity.addComponent<spk::MeshCollider>();
		const auto prepareStart = Clock::now();
		collider.bind(mesh);
		engine.addEntity(&entity);
		const double prepare = micros(prepareStart);
		const auto queryStart = Clock::now();
		for (int i = 0; i < 200; ++i)
		{
			const int index = (i * 97) % triangles;
			const spk::CollisionGeometry::Sphere sphere{{3.0f * (index % 1000) + 0.25f, 3.0f * (index / 1000) + 0.25f, 0}, 0.1f};
			const auto hit = engine.shapeCast(sphere, spk::Matrix4x4::identity(), {0, 0, -10});
			ASSERT_TRUE(hit.unresolved.empty());
			ASSERT_EQ(hit.hits.size(), 1u);
			EXPECT_NEAR(hit.hits[0].geometry.distance, 4.9, 1e-5);
		}
		const double query = micros(queryStart) / 200;
		std::cout << "[Shape cast mesh] triangles=" << triangles << " mesh_us=" << build << " preparation_us=" << prepare << " query_us=" << query << '\n';
#ifdef NDEBUG
		EXPECT_LT(query, 1500);
#endif
	}
}

TEST(ShapeCastBenchmark, ConvexPenetration)
{
	const spk::CollisionGeometry::Box a{{}, {2, 2, 2}}, b{{1.5f, 0, 0}, {2, 2, 2}};
	const auto identity = spk::Matrix4x4::identity();
	const auto start = Clock::now();
	for (int i = 0; i < 1000; ++i)
	{
		const auto result = spk::ShapeCasting::cast(a, identity, b, identity, {});
		ASSERT_EQ(result.status, spk::ShapeCasting::Status::InitialOverlap);
		ASSERT_TRUE(result.penetrationDepth);
		EXPECT_NEAR(*result.penetrationDepth, 0.5, 1e-6);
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
		spk::EngineHeadless engine;
		spk::Entity3D entity("mesh target");
		auto &collider = entity.addComponent<spk::MeshCollider>();
		collider.bind(target);
		engine.addEntity(&entity);
		const auto start = Clock::now();
		for (int i = 0; i < 200; ++i)
		{
			const int index = (i * 97) % count;
			const auto transform = spk::Matrix4x4::translation(3.0f * (index % 1000), 3.0f * (index / 1000), 0);
			const auto report = engine.shapeCast(source, transform, {0, 0, -10});
			ASSERT_TRUE(report.unresolved.empty());
			ASSERT_EQ(report.hits.size(), 1u);
			EXPECT_NEAR(report.hits.front().geometry.time, 0.5, 1e-9);
		}
		const double query = micros(start) / 200;
		const auto geometryBytes = target.vertices().size() * sizeof(spk::Vector3) + target.indices().size() * sizeof(target.indices()[0]);
		std::cout << "[Shape cast mesh pair] triangles=" << count << " query_us=" << query << " geometry_payload_bytes=" << geometryBytes << '\n';
#ifdef NDEBUG
		EXPECT_LT(query, 2000);
#endif
	}
}
