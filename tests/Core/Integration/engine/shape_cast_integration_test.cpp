#include <gtest/gtest.h>

#include <cmath>
#include <random>

#include "../../../Common/collision/shape_cast_voxel_fixture.hpp"
#include "collision/box_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/model_3d_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;

	TEST(ShapeCastIntegrationTest, LiveFiltersTiesAndOwnerExclusion)
	{
		EngineHeadless engine;
		Entity3D first("first"), second("second");
		auto &a = first.addComponent<BoxCollider>();
		auto &b = second.addComponent<BoxCollider>();
		first.transform().place({5, 0, 0});
		second.transform().place({5, 0, 0});
		first.setLayers({"cast-first"});
		second.setLayers({"cast-second"});
		first.setTags({"cast-target"});
		second.setTags({"cast-target"});
		engine.addEntity(&second);
		engine.addEntity(&first);
		const CollisionGeometry::Sphere sphere{};
		const auto identity = Matrix4x4::identity();
		const auto all = spk::services(&engine)->shapeCast.lock()->all(sphere, identity, {10, 0, 0});
		ASSERT_TRUE(all.unresolved.empty());
		ASSERT_EQ(all.hits.size(), 2u);
		EXPECT_EQ(all.hits[0].participant.collider, &a);
		EXPECT_EQ(all.hits[1].participant.collider, &b);
		Geometry::BVH::Filter filter;
		filter.layers = second.layerMask();
		filter.tags = second.tagMask();
		const auto filtered = spk::services(&engine)->shapeCast.lock()->cast(sphere, identity, {10, 0, 0}, filter);
		ASSERT_TRUE(filtered.unresolved.empty());
		ASSERT_EQ(filtered.hits.size(), 1u);
		EXPECT_EQ(filtered.hits.front().participant.collider, &b);
		first.addLayer("cast-second");
		const auto expanded = spk::services(&engine)->shapeCast.lock()->cast(sphere, identity, {10, 0, 0}, filter);
		ASSERT_TRUE(expanded.unresolved.empty());
		ASSERT_EQ(expanded.hits.size(), 1u);
		EXPECT_EQ(expanded.hits.front().participant.collider, &a);
		const auto excluded = spk::services(&engine)->shapeCast.lock()->cast(sphere, identity, {10, 0, 0}, filter, &first);
		ASSERT_TRUE(excluded.unresolved.empty());
		ASSERT_EQ(excluded.hits.size(), 1u);
		EXPECT_EQ(excluded.hits.front().participant.collider, &b);
		second.deactivate();
		first.removeTag("cast-target");
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, {10, 0, 0}, filter), ShapeCastAnyResult::Miss);
		first.addTag("cast-target");
		first.transform().place({5, 5, 0});
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, {10, 0, 0}, filter), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, MeshSurfaceAndReverseFrame)
	{
		Geometry::Mesh::Builder builder;
		const auto a = builder.addVertex({5, -5, -5});
		const auto b = builder.addVertex({5, 5, -5});
		const auto c = builder.addVertex({5, 0, 5});
		builder.addTriangle(a, b, c);
		const auto mesh = std::move(builder).build();
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Sphere sphere{};
		const auto forward = cast(sphere, identity, mesh, identity, {10, 0, 0});
		const auto reverse = cast(mesh, identity, sphere, identity, {-10, 0, 0});
		ASSERT_EQ(forward.status, Status::Impact);
		ASSERT_EQ(reverse.status, Status::Impact);
		EXPECT_NEAR(forward.distance, 4.5, 1e-5);
		EXPECT_NEAR(forward.time, reverse.time, 1e-7);
		ASSERT_TRUE(forward.normal);
		ASSERT_TRUE(reverse.normal);
		EXPECT_NEAR(forward.normal->x, -1, 1e-5);
		EXPECT_NEAR(reverse.normal->x, 1, 1e-5);
		EXPECT_EQ(cast(mesh, identity, mesh, identity, {}).status, Status::InitialContact);
		const auto meshHit = cast(mesh, Matrix4x4::translation(-5, 0, 0), mesh, identity, {10, 0, 0});
		ASSERT_EQ(meshHit.status, Status::Impact);
		EXPECT_NEAR(meshHit.time, 0.5, 1e-9);
		ASSERT_TRUE(meshHit.normal);
		EXPECT_NEAR(meshHit.normal->x, -1, 1e-9);
		EXPECT_EQ(cast(mesh, Matrix4x4::translation(-5, 20, 0), mesh, identity, {10, 0, 0}).status, Status::Miss);
	}

	TEST(ShapeCastIntegrationTest, ArticulatedGeometryIdentityFollowsPose)
	{
		Model3D::Blueprint::Builder builder;
		auto &root = builder.setRoot<Model3D::Blueprint::Element>("root");
		root.addAttachmentPoint("joint", {});
		auto &arm = root.attach<Model3D::Blueprint::Element>("joint", "arm");
		arm.addCollisionGeometry(CollisionGeometry::Box{{0, -1, 0}, {0.4f, 0.4f, 0.4f}});
		Model3D::ObjectHeadless model(builder.build());
		EngineHeadless engine;
		Entity3D entity("character");
		auto &collider = entity.addComponent<Model3DCollider>();
		collider.bind(&model);
		engine.addEntity(&entity);
		const CollisionGeometry::Sphere sphere{{1, 0, 3}, 0.1f};
		const auto identity = Matrix4x4::identity();
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, {0, 0, -6}), ShapeCastAnyResult::Miss);
		model.attachment("root", "joint").setRotation(Vector3{0, 0, 90});
		const auto hit = spk::services(&engine)->shapeCast.lock()->cast(sphere, identity, {0, 0, -6});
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
		const CollisionGeometry::Box box{{}, {0.5f, 0.5f, 0.5f}};
		const auto hit = spk::services(&engine)->shapeCast.lock()->cast(box, Matrix4x4::translation(-3, 0.5f, 0.5f), {6, 0, 0});
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_EQ(hit.hits.front().participant.collider, &collider);
		EXPECT_NEAR(hit.hits.front().geometry.distance, 2.75, 1e-6);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(box, Matrix4x4::translation(-3, 2, 0.5f), {6, 0, 0}), ShapeCastAnyResult::Miss);
		terrain.transform().move({0, 3, 0});
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(box, Matrix4x4::translation(-3, 0.5f, 0.5f), {6, 0, 0}), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, CoplanarMeshSweepAndOpening)
	{
		Geometry::Mesh::Builder builder;
		const auto a = builder.addVertex({0, 0, 0});
		const auto b = builder.addVertex({1, 0, 0});
		const auto c = builder.addVertex({0, 1, 0});
		builder.addTriangle(a, b, c);
		const auto triangle = std::move(builder).build();
		const auto identity = Matrix4x4::identity();
		const auto hit = cast(triangle, Matrix4x4::translation(-3, 0, 0), triangle, identity, {4, 0, 0});
		ASSERT_EQ(hit.status, Status::Impact);
		EXPECT_NEAR(hit.time, 0.5, 1e-9);
		EXPECT_EQ(cast(triangle, Matrix4x4::translation(-3, 2, 0), triangle, identity, {4, 0, 0}).status, Status::Miss);
	}

	TEST(ShapeCastIntegrationTest, SeededSphereTimesMatchIndependentCrossSection)
	{
		std::mt19937 random(8421);
		std::uniform_real_distribution<float> lateral(-3, 3);
		const auto identity = Matrix4x4::identity();
		for (int i = 0; i < 500; ++i)
		{
			SCOPED_TRACE(i);
			const float y = lateral(random);
			const CollisionGeometry::Sphere a{{0, y, 0}, 0.75f}, b{{5, 0, 0}, 0.75f};
			const double remaining = 2.25 - static_cast<double>(y) * y;
			const auto result = cast(a, identity, b, identity, {10, 0, 0});
			if (remaining < 0)
			{
				EXPECT_EQ(result.status, Status::Miss);
			}
			else
			{
				ASSERT_EQ(result.status, Status::Impact);
				EXPECT_NEAR(result.distance, 5 - std::sqrt(remaining), 1e-9);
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
		const Point motion{10, 0, 0};
		const auto forward = cast(source, identity, target, identity, motion);
		const auto reverse = cast(target, identity, source, identity, -motion);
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
		EXPECT_FALSE(distance(source, identity, target, identity));
	}

	TEST(ShapeCastIntegrationTest, MovingArticulatedColliderPreservesSourceIdentity)
	{
		Model3D::Blueprint::Builder builder;
		auto &root = builder.setRoot<Model3D::Blueprint::Element>("root");
		root.addCollisionGeometry(CollisionGeometry::Box{{0, 3, 0}, {1, 1, 1}});
		root.addAttachmentPoint("joint", {});
		auto &arm = root.attach<Model3D::Blueprint::Element>("joint", "arm");
		arm.addCollisionGeometry(CollisionGeometry::Box{{0, -1, 0}, {0.4f, 0.4f, 0.4f}});
		Model3D::ObjectHeadless model(builder.build());
		EngineHeadless engine;
		Entity3D source("moving model"), target("target");
		auto &moving = source.addComponent<Model3DCollider>();
		moving.bind(&model);
		auto &obstacle = target.addComponent<BoxCollider>();
		target.transform().place({4, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(moving, {6, 0, 0}), ShapeCastAnyResult::Miss);
		model.attachment("root", "joint").setRotation(Vector3{0, 0, 90});
		const auto hit = spk::services(&engine)->shapeCast.lock()->all(moving, {6, 0, 0});
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_EQ(hit.hits.front().moving.collider, &moving);
		EXPECT_EQ(hit.hits.front().moving.elementName, "arm");
		EXPECT_EQ(hit.hits.front().participant.collider, &obstacle);
		EXPECT_NEAR(hit.hits.front().geometry.distance, 2.3, 1e-5);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(moving, {6, 0, 0}), ShapeCastAnyResult::Hit);
		target.deactivate();
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(moving, {6, 0, 0}), ShapeCastAnyResult::Miss);
	}
}
