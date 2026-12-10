#include <gtest/gtest.h>

#include <cmath>
#include <random>

#include "../../../../../src/engine/collision/mesh_contact.hpp"
#include "../../../../Common/engine/collision/mesh_fixtures.hpp"
#include "../../../../Common/engine/collision/shape_cast_voxel_fixture.hpp"
#include "engine/collision/chunk_collider.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/collision/model_3d_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/services.hpp"
#include "geometry/primitive_mesh.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;

	TEST(ShapeCastIntegrationTest, LiveFiltersTiesAndOwnerExclusion)
	{
		EngineHeadless engine;
		Entity3D first("first"), second("second"), source("source");
		auto &a = sparkle_test::collision::addMesh(first, sparkle_test::collision::Box{});
		auto &b = sparkle_test::collision::addMesh(second, sparkle_test::collision::Box{});
		first.transform().place({5, 0, 0});
		second.transform().place({5, 0, 0});
		first.setLayers({"cast-first"});
		second.setLayers({"cast-second"});
		first.setTags({"cast-target"});
		second.setTags({"cast-target"});
		engine.addEntity(&second);
		engine.addEntity(&first);
		auto &sphere = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		engine.addEntity(&source);
		const auto all = spk::services(&engine)->shapeCast->all(sphere, {10, 0, 0});
		ASSERT_TRUE(all.unresolved.empty());
		ASSERT_EQ(all.hits.size(), 2u);
		EXPECT_EQ(all.hits[0].participant.collider, &a);
		EXPECT_EQ(all.hits[1].participant.collider, &b);
		Geometry::BVH::Filter filter;
		filter.layers = second.layerMask();
		filter.tags = second.tagMask();
		const auto filtered = spk::services(&engine)->shapeCast->cast(sphere, {10, 0, 0}, filter);
		ASSERT_TRUE(filtered.unresolved.empty());
		ASSERT_EQ(filtered.hits.size(), 1u);
		EXPECT_EQ(filtered.hits.front().participant.collider, &b);
		first.addLayer("cast-second");
		const auto expanded = spk::services(&engine)->shapeCast->cast(sphere, {10, 0, 0}, filter);
		ASSERT_TRUE(expanded.unresolved.empty());
		ASSERT_EQ(expanded.hits.size(), 1u);
		EXPECT_EQ(expanded.hits.front().participant.collider, &a);
		const auto excluded = spk::services(&engine)->shapeCast->cast(sphere, {10, 0, 0}, filter, &first);
		ASSERT_TRUE(excluded.unresolved.empty());
		ASSERT_EQ(excluded.hits.size(), 1u);
		EXPECT_EQ(excluded.hits.front().participant.collider, &b);
		second.deactivate();
		first.removeTag("cast-target");
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(sphere, {10, 0, 0}, filter), ShapeCastAnyResult::Miss);
		first.addTag("cast-target");
		first.transform().place({5, 5, 0});
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(sphere, {10, 0, 0}, filter), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, MeshSurfaceAndReverseFrame)
	{
		Geometry::Mesh::Builder builder;
		const auto a = builder.addVertex({5, -5, -5});
		const auto b = builder.addVertex({5, 5, -5});
		const auto c = builder.addVertex({5, 0, 5});
		builder.addTriangle(a, b, c);
		const auto mesh = std::move(builder).build();
		EngineHeadless engine;
		Entity3D source("sphere"), target("mesh"), second("second mesh");
		auto &sphere = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		auto &wall = target.addComponent<MeshCollider>();
		wall.bind(mesh);
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto service = spk::services(&engine)->shapeCast;
		const auto forwardReport = service->cast(sphere, {10, 0, 0});
		const auto reverseReport = service->cast(wall, {-10, 0, 0});
		ASSERT_TRUE(forwardReport.unresolved.empty());
		ASSERT_TRUE(reverseReport.unresolved.empty());
		ASSERT_EQ(forwardReport.hits.size(), 1u);
		ASSERT_EQ(reverseReport.hits.size(), 1u);
		EXPECT_EQ(forwardReport.hits.front().moving.collider, &sphere);
		EXPECT_EQ(reverseReport.hits.front().moving.collider, &wall);
		EXPECT_EQ(forwardReport.hits.front().participant.collider, &wall);
		EXPECT_EQ(reverseReport.hits.front().participant.collider, &sphere);
		const auto &forward = forwardReport.hits.front().geometry;
		const auto &reverse = reverseReport.hits.front().geometry;
		ASSERT_EQ(forward.status, Status::Impact);
		ASSERT_EQ(reverse.status, Status::Impact);
		EXPECT_NEAR(forward.distance, 4.5, 1e-5);
		EXPECT_NEAR(forward.time, reverse.time, 1e-7);
		ASSERT_TRUE(forward.normal);
		ASSERT_TRUE(reverse.normal);
		EXPECT_NEAR(forward.normal->x, -1, 1e-5);
		EXPECT_NEAR(reverse.normal->x, 1, 1e-5);
		source.deactivate();
		auto &other = second.addComponent<MeshCollider>();
		other.bind(mesh);
		engine.addEntity(&second);
		const auto initial = service->cast(other, {});
		ASSERT_TRUE(initial.unresolved.empty());
		ASSERT_EQ(initial.hits.size(), 1u);
		EXPECT_EQ(initial.hits.front().moving.collider, &other);
		EXPECT_EQ(initial.hits.front().participant.collider, &wall);
		EXPECT_EQ(initial.hits.front().geometry.status, Status::InitialContact);
		second.transform().place({-5, 0, 0});
		const auto meshReport = service->cast(other, {10, 0, 0});
		ASSERT_TRUE(meshReport.unresolved.empty());
		ASSERT_EQ(meshReport.hits.size(), 1u);
		EXPECT_EQ(meshReport.hits.front().moving.collider, &other);
		EXPECT_EQ(meshReport.hits.front().participant.collider, &wall);
		const auto &meshHit = meshReport.hits.front().geometry;
		ASSERT_EQ(meshHit.status, Status::Impact);
		EXPECT_NEAR(meshHit.time, 0.5, 1e-9);
		ASSERT_TRUE(meshHit.normal);
		EXPECT_NEAR(meshHit.normal->x, -1, 1e-9);
		second.transform().place({-5, 20, 0});
		EXPECT_EQ(service->any(other, {10, 0, 0}), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, ArticulatedGeometryIdentityFollowsPose)
	{
		Model3D::Blueprint::Builder builder;
		auto &root = builder.setRoot<Model3D::Blueprint::Element>("root");
		root.addAttachmentPoint("joint", {});
		auto &arm = root.attach<Model3D::Blueprint::Element>("joint", "arm");
		arm.addCollisionGeometry(Geometry::Primitives::box({0, -1, 0}, {0.4f, 0.4f, 0.4f}));
		Model3D::ObjectHeadless model(builder.build());
		EngineHeadless engine;
		Entity3D entity("character");
		auto &collider = entity.addComponent<Model3DCollider>();
		collider.bind(&model);
		engine.addEntity(&entity);
		Entity3D source("source");
		auto &sphere = sparkle_test::collision::addMesh(source, sparkle_test::collision::Sphere{});
		sphere.bind(sparkle_test::collision::Sphere{{}, 0.1f});
		source.transform().place({1, 0, 3});
		engine.addEntity(&source);
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(sphere, {0, 0, -6}), ShapeCastAnyResult::Miss);
		model.attachment("root", "joint").setRotation(Vector3{0, 0, 90});
		const auto hit = spk::services(&engine)->shapeCast->cast(sphere, {0, 0, -6});
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_EQ(hit.hits[0].participant.elementName, "arm");
		EXPECT_EQ(hit.hits[0].participant.collider, &collider);
		EXPECT_NEAR(hit.hits[0].geometry.distance, 2.7, 1e-5);
	}

	TEST(ShapeCastIntegrationTest, BakedVoxelDepthMeshPreservesOpening)
	{
		const auto voxel = sparkle_test::shape_cast::voxelOpening();
		ASSERT_FALSE(voxel.depthMesh().empty());
		EngineHeadless engine;
		Entity3D terrain("voxel terrain");
		auto &collider = terrain.addComponent<MeshCollider>();
		collider.bind(voxel.depthMesh());
		engine.addEntity(&terrain);
		Entity3D source("source");
		auto &box = sparkle_test::collision::addMesh(source, sparkle_test::collision::Box{});
		box.bind(sparkle_test::collision::Box{{}, {0.5f, 0.5f, 0.5f}});
		source.transform().place({-3, 0.5f, 0.5f});
		engine.addEntity(&source);
		const auto hit = spk::services(&engine)->shapeCast->cast(box, {6, 0, 0});
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_EQ(hit.hits.front().participant.collider, &collider);
		EXPECT_NEAR(hit.hits.front().geometry.distance, 2.75, 1e-6);
		source.transform().place({-3, 2, 0.5f});
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(box, {6, 0, 0}), ShapeCastAnyResult::Miss);
		terrain.transform().move({0, 3, 0});
		source.transform().place({-3, 0.5f, 0.5f});
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(box, {6, 0, 0}), ShapeCastAnyResult::Miss);
	}

	TEST(ChunkColliderQueryIntegrationTest, BakedVoxelDepthMeshPreservesOpening)
	{
		const auto voxel = sparkle_test::shape_cast::voxelOpening();
		ASSERT_FALSE(voxel.depthMesh().empty());
		EngineHeadless engine;
		Entity3D terrain("voxel terrain");
		auto &collider = terrain.addComponent<ChunkCollider>();
		collider.bind(voxel.depthMesh());
		engine.addEntity(&terrain);
		Entity3D source("source");
		auto &box = sparkle_test::collision::addMesh(source, sparkle_test::collision::Box{});
		box.bind(sparkle_test::collision::Box{{}, {0.5f, 0.5f, 0.5f}});
		source.transform().place({-3, 0.5f, 0.5f});
		engine.addEntity(&source);
		const auto hit = spk::services(&engine)->shapeCast->cast(box, {6, 0, 0});
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_EQ(hit.hits.front().participant.collider, &collider);
		EXPECT_NEAR(hit.hits.front().geometry.distance, 2.75, 1e-6);
		source.transform().place({-3, 2, 0.5f});
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(box, {6, 0, 0}), ShapeCastAnyResult::Miss);
		terrain.transform().move({0, 3, 0});
		source.transform().place({-3, 0.5f, 0.5f});
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(box, {6, 0, 0}), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, CoplanarMeshSweepAndOpening)
	{
		Geometry::Mesh::Builder builder;
		const auto a = builder.addVertex({0, 0, 0});
		const auto b = builder.addVertex({1, 0, 0});
		const auto c = builder.addVertex({0, 1, 0});
		builder.addTriangle(a, b, c);
		const auto triangle = std::move(builder).build();
		EngineHeadless engine;
		Entity3D source("source triangle"), target("target triangle");
		auto &moving = source.addComponent<MeshCollider>();
		auto &obstacle = target.addComponent<MeshCollider>();
		moving.bind(triangle);
		obstacle.bind(triangle);
		source.transform().place({-3, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto service = spk::services(&engine)->shapeCast;
		const auto report = service->cast(moving, {4, 0, 0});
		ASSERT_TRUE(report.unresolved.empty());
		ASSERT_EQ(report.hits.size(), 1u);
		EXPECT_EQ(report.hits.front().moving.collider, &moving);
		EXPECT_EQ(report.hits.front().participant.collider, &obstacle);
		const auto &hit = report.hits.front().geometry;
		ASSERT_EQ(hit.status, Status::Impact);
		EXPECT_NEAR(hit.time, 0.5, 1e-9);
		source.transform().place({-3, 2, 0});
		EXPECT_EQ(service->any(moving, {4, 0, 0}), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, SeededBoxMeshTimesMatchIndependentIntervals)
	{
		EngineHeadless engine;
		Entity3D source("source"), target("target");
		auto &a = sparkle_test::collision::addMesh(source, sparkle_test::collision::Box{});
		sparkle_test::collision::addMesh(target, sparkle_test::collision::Box{});
		engine.addEntity(&source);
		engine.addEntity(&target);
		std::mt19937 random(1623);
		std::uniform_real_distribution<float> x(2, 9), y(-2, 2);
		for (int k = 0; k < 100; ++k)
		{
			const Vector3 position{x(random), y(random), 0};
			target.transform().place(position);
			const auto report = spk::services(&engine)->shapeCast->cast(a, {10, 0, 0});
			ASSERT_TRUE(report.unresolved.empty());
			if (std::abs(position.y) > 1)
			{
				EXPECT_TRUE(report.hits.empty());
			}
			else
			{
				ASSERT_EQ(report.hits.size(), 1u);
				EXPECT_NEAR(report.hits.front().geometry.time, (position.x - 1) / 10.0, 1e-7);
			}
		}
	}

	TEST(ShapeCastIntegrationTest, MeshPairSelectsEarliestTriangleAndReverseFrame)
	{
		Geometry::Mesh::Builder sourceBuilder;
		const auto a = sourceBuilder.addVertex({0, -0.5f, -0.5f});
		const auto b = sourceBuilder.addVertex({0, 0.5f, -0.5f});
		const auto c = sourceBuilder.addVertex({0, 0, 0.5f});
		sourceBuilder.addTriangle(a, b, c);
		const auto source = std::move(sourceBuilder).build();
		Geometry::Mesh::Builder targetBuilder;
		for (const float x : {7.0f, 3.0f})
		{
			const auto i = targetBuilder.addVertex({x, -2, -2});
			const auto j = targetBuilder.addVertex({x, 2, -2});
			const auto k = targetBuilder.addVertex({x, 0, 2});
			targetBuilder.addTriangle(i, j, k);
		}
		const auto target = std::move(targetBuilder).build();
		const auto identity = Matrix4x4::identity();
		EngineHeadless engine;
		Entity3D sourceEntity("source mesh"), targetEntity("target mesh");
		auto &moving = sourceEntity.addComponent<MeshCollider>();
		auto &obstacle = targetEntity.addComponent<MeshCollider>();
		moving.bind(source);
		obstacle.bind(target);
		engine.addEntity(&sourceEntity);
		engine.addEntity(&targetEntity);
		const auto service = spk::services(&engine)->shapeCast;
		const Point motion{10, 0, 0};
		const auto forwardReport = service->cast(moving, motion);
		const auto reverseReport = service->cast(obstacle, -motion);
		ASSERT_TRUE(forwardReport.unresolved.empty());
		ASSERT_TRUE(reverseReport.unresolved.empty());
		ASSERT_EQ(forwardReport.hits.size(), 1u);
		ASSERT_EQ(reverseReport.hits.size(), 1u);
		EXPECT_EQ(forwardReport.hits.front().moving.collider, &moving);
		EXPECT_EQ(reverseReport.hits.front().moving.collider, &obstacle);
		EXPECT_EQ(forwardReport.hits.front().participant.collider, &obstacle);
		EXPECT_EQ(reverseReport.hits.front().participant.collider, &moving);
		const auto &forward = forwardReport.hits.front().geometry;
		const auto &reverse = reverseReport.hits.front().geometry;
		ASSERT_EQ(forward.status, Status::Impact);
		ASSERT_EQ(reverse.status, Status::Impact);
		EXPECT_NEAR(forward.time, 0.3, 1e-9);
		EXPECT_NEAR(reverse.time, forward.time, 1e-9);
		ASSERT_TRUE(forward.normal && reverse.normal);
		EXPECT_NEAR(forward.normal->x, -1, 1e-9);
		EXPECT_NEAR(reverse.normal->x, 1, 1e-9);
		ASSERT_TRUE(forward.witness && reverse.witness);
		EXPECT_NEAR(forward.witness->moving.x, 3, 1e-9);
		EXPECT_NEAR(forward.witness->obstacle.x, 3, 1e-9);
		EXPECT_NEAR(reverse.witness->moving.x, 0, 1e-9);
		EXPECT_NEAR(reverse.witness->obstacle.x, 0, 1e-9);
		EXPECT_FALSE(forward.penetrationDepth);
	}

	TEST(ShapeCastIntegrationTest, MeshPairEarliestImpactWithLargeAndDefaultLeaves)
	{
		Geometry::Mesh::Builder sourceBuilder;
		const auto a = sourceBuilder.addVertex({0, 0, 0});
		const auto b = sourceBuilder.addVertex({0, 1, 0});
		const auto c = sourceBuilder.addVertex({0, 0, 1});
		sourceBuilder.addTriangle(a, b, c);
		const auto sourceMesh = std::move(sourceBuilder).build();
		Geometry::Mesh::Builder targetBuilder;
		// Far triangles precede near ones in the original index order.
		for (int x = 66; x >= 3; --x)
		{
			const float distance = static_cast<float>(x);
			const auto i = targetBuilder.addVertex({distance, 0, 0});
			const auto j = targetBuilder.addVertex({distance, 1, 0});
			const auto k = targetBuilder.addVertex({distance, 0, 1});
			targetBuilder.addTriangle(i, j, k);
		}
		const auto targetMesh = std::move(targetBuilder).build();
		for (const std::size_t trianglesPerLeaf : {8u, 64u})
		{
			SCOPED_TRACE(trianglesPerLeaf);
			EngineHeadless engine;
			Entity3D source("moving mesh"), target("mesh layers");
			auto &moving = source.addComponent<MeshCollider>();
			auto &obstacle = target.addComponent<MeshCollider>();
			moving.bind(sourceMesh);
			Geometry::MeshBVH::Builder acceleration;
			acceleration.setMesh(targetMesh);
			acceleration.setTrianglePerLeaf(trianglesPerLeaf);
			obstacle.bind(MeshContact::prepare(std::move(acceleration).build()));
			engine.addEntity(&source);
			engine.addEntity(&target);
			const auto service = services(&engine)->shapeCast;
			const auto report = service->cast(moving, {100, 0, 0});
			ASSERT_TRUE(report.unresolved.empty());
			ASSERT_EQ(report.hits.size(), 1u);
			const auto &hit = report.hits.front().geometry;
			EXPECT_EQ(hit.status, Status::Impact);
			EXPECT_NEAR(hit.time, 0.03, 1e-9);
			ASSERT_TRUE(hit.normal && hit.witness);
			EXPECT_NEAR(hit.normal->x, -1, 1e-9);
			EXPECT_NEAR(hit.witness->moving.x, 3, 1e-9);
			source.transform().place({3, 0, 0});
			EXPECT_EQ(moving.contactCount(), 1u);
			source.transform().place({0, 2, 0});
			EXPECT_EQ(service->any(moving, {100, 0, 0}), ShapeCastAnyResult::Miss);
		}
	}

	TEST(ShapeCastIntegrationTest, MovingArticulatedColliderPreservesSourceIdentity)
	{
		Model3D::Blueprint::Builder builder;
		auto &root = builder.setRoot<Model3D::Blueprint::Element>("root");
		root.addCollisionGeometry(Geometry::Primitives::box({0, 3, 0}, {1, 1, 1}));
		root.addAttachmentPoint("joint", {});
		auto &arm = root.attach<Model3D::Blueprint::Element>("joint", "arm");
		arm.addCollisionGeometry(Geometry::Primitives::box({0, -1, 0}, {0.4f, 0.4f, 0.4f}));
		Model3D::ObjectHeadless model(builder.build());
		EngineHeadless engine;
		Entity3D source("moving model"), target("target");
		auto &moving = source.addComponent<Model3DCollider>();
		moving.bind(&model);
		auto &obstacle = sparkle_test::collision::addMesh(target, sparkle_test::collision::Box{});
		target.transform().place({4, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(moving, {6, 0, 0}), ShapeCastAnyResult::Miss);
		model.attachment("root", "joint").setRotation(Vector3{0, 0, 90});
		const auto hit = spk::services(&engine)->shapeCast->all(moving, {6, 0, 0});
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_EQ(hit.hits.front().moving.collider, &moving);
		EXPECT_EQ(hit.hits.front().moving.elementName, "arm");
		EXPECT_EQ(hit.hits.front().participant.collider, &obstacle);
		EXPECT_NEAR(hit.hits.front().geometry.distance, 2.3, 1e-5);
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(moving, {6, 0, 0}), ShapeCastAnyResult::Hit);
		target.deactivate();
		EXPECT_EQ(spk::services(&engine)->shapeCast->any(moving, {6, 0, 0}), ShapeCastAnyResult::Miss);
	}
}
