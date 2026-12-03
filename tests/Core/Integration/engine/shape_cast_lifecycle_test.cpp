#include <gtest/gtest.h>

#include <algorithm>
#include <memory>

#include "../../../Common/collision/shape_cast_oracles.hpp"
#include "../../../Common/collision/shape_cast_voxel_fixture.hpp"
#include "collision/box_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/model_3d_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;
	using namespace spk::ShapeCasting;
	using namespace sparkle_test::collision;

	class BoundsOnlyCollider final : public Collider
	{
	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override
		{
			return {{2, -1, -1}, {3, 1, 1}};
		}
	};

	TEST(ShapeCastIntegrationTest, BoundsOnlyIsIndeterminateNotMiss)
	{
		EngineHeadless engine;
		Entity3D unknown("unknown"), known("known");
		auto &unsupported = unknown.addComponent<BoundsOnlyCollider>();
		known.addComponent<BoxCollider>();
		known.transform().place({5, 0, 0});
		engine.addEntity(&unknown);
		const auto identity = Matrix4x4::identity();
		const CollisionGeometry::Sphere sphere{};
		const Point motion{10, 0, 0};
		const auto report = spk::services(&engine)->shapeCast.lock()->cast(sphere, identity, motion);
		ASSERT_EQ(report.unresolved.size(), 1u);
		EXPECT_EQ(report.unresolved.front().participant.collider, &unsupported);
		EXPECT_EQ(report.unresolved.front().geometry.status, Status::Unsupported);
		EXPECT_TRUE(report.hits.empty());
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Indeterminate);
		engine.addEntity(&known);
		const auto all = spk::services(&engine)->shapeCast.lock()->all(sphere, identity, motion);
		ASSERT_EQ(all.hits.size(), 1u);
		ASSERT_EQ(all.unresolved.size(), 1u);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Hit);
		unknown.deactivate();
		EXPECT_TRUE(spk::services(&engine)->shapeCast.lock()->cast(sphere, identity, motion).unresolved.empty());
	}

	TEST(ShapeCastIntegrationTest, SameOwnerSiblingExclusionIsExplicit)
	{
		EngineHeadless engine;
		Entity3D entity("two colliders");
		auto &first = entity.addComponent<BoxCollider>("first");
		auto &second = entity.addComponent<BoxCollider>("second");
		second.setCenter({3, 0, 0});
		engine.addEntity(&entity);
		const auto result = spk::services(&engine)->shapeCast.lock()->all(first, {5, 0, 0});
		ASSERT_TRUE(result.unresolved.empty());
		ASSERT_EQ(result.hits.size(), 1u);
		EXPECT_EQ(result.hits.front().participant.collider, &second);
		EXPECT_TRUE(spk::services(&engine)->shapeCast.lock()->all(first, {5, 0, 0}, {}, &entity).hits.empty());
	}

	TEST(ShapeCastIntegrationTest, ComponentRemovalAndExternalReattachment)
	{
		EngineHeadless engine;
		Entity3D first("first"), second("second");
		first.transform().place({4, 0, 0});
		second.transform().place({4, 5, 0});
		engine.addEntity(&first);
		engine.addEntity(&second);
		const CollisionGeometry::Sphere sphere{};
		const auto identity = Matrix4x4::identity();
		const Point motion{8, 0, 0};
		auto &owned = first.addComponent<BoxCollider>();
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Hit);
		first.removeComponent(owned);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Miss);
		BoxCollider external;
		external.attach(&first);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Hit);
		external.attach(&second);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Miss);
		external.attach(nullptr);
		EXPECT_EQ(spk::services(&engine)->colliders.lock()->count(), 0u);
	}

	TEST(ShapeCastIntegrationTest, EntityDestructionRemovesCastTarget)
	{
		EngineHeadless engine;
		const CollisionGeometry::Sphere sphere{};
		const auto identity = Matrix4x4::identity();
		{
			auto entity = std::make_unique<Entity3D>("temporary");
			entity->addComponent<BoxCollider>();
			entity->transform().place({5, 0, 0});
			engine.addEntity(entity.get());
			EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, {10, 0, 0}), ShapeCastAnyResult::Hit);
		}
		EXPECT_EQ(spk::services(&engine)->colliders.lock()->count(), 0u);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, {10, 0, 0}), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, IndependentEngineTransfer)
	{
		EngineHeadless first, second;
		Entity3D entity("transfer");
		entity.addComponent<BoxCollider>();
		entity.transform().place({5, 0, 0});
		const CollisionGeometry::Sphere sphere{};
		const auto identity = Matrix4x4::identity();
		const Point motion{10, 0, 0};
		first.addEntity(&entity);
		EXPECT_EQ(spk::services(&first)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Hit);
		EXPECT_EQ(spk::services(&second)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Miss);
		first.removeEntity(&entity);
		second.addEntity(&entity);
		EXPECT_EQ(spk::services(&first)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Miss);
		EXPECT_EQ(spk::services(&second)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Hit);
	}

	TEST(ShapeCastIntegrationTest, ParentTransformAndActivationUpdateQueries)
	{
		EngineHeadless engine;
		Entity3D parent("parent"), child("child", &parent);
		child.addComponent<BoxCollider>();
		child.transform().place({4, 0, 0});
		engine.addEntity(&parent);
		const CollisionGeometry::Sphere sphere{};
		const auto identity = Matrix4x4::identity();
		const Point motion{8, 0, 0};
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Hit);
		parent.transform().place({0, 5, 0});
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Miss);
		parent.transform().place({});
		parent.deactivate();
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Miss);
		parent.activate();
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(sphere, identity, motion), ShapeCastAnyResult::Hit);
	}

	TEST(ShapeCastIntegrationTest, EmptyAndUnboundColliders)
	{
		EngineHeadless engine;
		Entity3D entity("empty"), target("target");
		auto &mesh = entity.addComponent<MeshCollider>();
		auto &model = entity.addComponent<Model3DCollider>();
		target.addComponent<BoxCollider>();
		target.transform().place({5, 0, 0});
		engine.addEntity(&entity);
		engine.addEntity(&target);
		EXPECT_FALSE(mesh.hasGeometry());
		EXPECT_FALSE(model.hasGeometry());
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(mesh, {10, 0, 0}), ShapeCastAnyResult::Miss);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(model, {10, 0, 0}), ShapeCastAnyResult::Miss);
		EXPECT_TRUE(spk::services(&engine)->shapeCast.lock()->all(mesh, {10, 0, 0}).unresolved.empty());
		mesh.bind(wallWithOpening());
		EXPECT_TRUE(mesh.hasGeometry());
		mesh.unbind();
		EXPECT_FALSE(mesh.hasGeometry());
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(mesh, {10, 0, 0}), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, NestedModelGeometryAndIdentity)
	{
		Model3D::Blueprint::Builder builder;
		auto &root = builder.setRoot<Model3D::Blueprint::Element>("root");
		root.addAttachmentPoint("shoulder", {});
		auto &arm = root.attach<Model3D::Blueprint::Element>("shoulder", "arm");
		arm.addAttachmentPoint("wrist", {0, -1, 0});
		auto &hand = arm.attach<Model3D::Blueprint::Element>("wrist", "hand");
		hand.addCollisionGeometry(CollisionGeometry::Sphere{{0, -1, 0}, 0.25f});
		hand.addCollisionGeometry(CollisionGeometry::Sphere{{0, -2, 0}, 0.25f});
		Model3D::ObjectHeadless model(builder.build());
		EngineHeadless engine;
		Entity3D entity("nested model");
		auto &collider = entity.addComponent<Model3DCollider>();
		collider.bind(&model);
		engine.addEntity(&entity);
		const CollisionGeometry::Sphere probe{{2, 0, 3}, 0.1f};
		const auto identity = Matrix4x4::identity();
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(probe, identity, {0, 0, -6}), ShapeCastAnyResult::Miss);
		model.attachment("root", "shoulder").setRotation(Vector3{0, 0, 90});
		const auto hit = spk::services(&engine)->shapeCast.lock()->all(probe, identity, {0, 0, -6});
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_EQ(hit.hits.front().participant.elementName, "hand");
		EXPECT_EQ(hit.hits.front().participant.geometryIndex, 0u);
		EXPECT_NEAR(hit.hits.front().geometry.distance, 2.65, 1e-5);
	}

	TEST(ShapeCastIntegrationTest, CompositeSourceReportsEveryGeometry)
	{
		Model3D::Blueprint::Builder builder;
		auto &root = builder.setRoot<Model3D::Blueprint::Element>("root");
		root.addCollisionGeometry(CollisionGeometry::Box{{-1, 0, 0}, {1, 1, 1}});
		root.addCollisionGeometry(CollisionGeometry::Box{{1, 0, 0}, {1, 1, 1}});
		Model3D::ObjectHeadless model(builder.build());
		EngineHeadless engine;
		Entity3D source("source"), target("target");
		auto &composite = source.addComponent<Model3DCollider>();
		composite.bind(&model);
		target.addComponent<BoxCollider>();
		target.transform().place({5, 0, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto all = spk::services(&engine)->shapeCast.lock()->all(composite, {10, 0, 0});
		ASSERT_TRUE(all.unresolved.empty());
		ASSERT_EQ(all.hits.size(), 2u);
		EXPECT_EQ(all.hits[0].moving.geometryIndex, 1u);
		EXPECT_EQ(all.hits[1].moving.geometryIndex, 0u);
		EXPECT_NEAR(all.hits[0].geometry.distance, 3, 1e-6);
		EXPECT_NEAR(all.hits[1].geometry.distance, 5, 1e-6);
		const auto closest = spk::services(&engine)->shapeCast.lock()->cast(composite, {10, 0, 0});
		ASSERT_EQ(closest.hits.size(), 1u);
		EXPECT_EQ(closest.hits.front().moving.geometryIndex, 1u);
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(composite, {10, 0, 0}), ShapeCastAnyResult::Hit);
	}

	TEST(ShapeCastIntegrationTest, VoxelMeshReplacementClosesAndReopensPassage)
	{
		EngineHeadless engine;
		Entity3D terrain("terrain");
		auto &mesh = terrain.addComponent<MeshCollider>();
		const auto opening = sparkle_test::shape_cast::voxelOpening();
		const auto filled = sparkle_test::shape_cast::voxelOpening(true);
		mesh.bind(opening.depthMesh());
		engine.addEntity(&terrain);
		const CollisionGeometry::Box box{{}, {0.5f, 0.5f, 0.5f}};
		const auto start = Matrix4x4::translation(-3, 2, 0.5f);
		const Point motion{6, 0, 0};
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(box, start, motion), ShapeCastAnyResult::Miss);
		mesh.bind(filled.depthMesh());
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(box, start, motion), ShapeCastAnyResult::Hit);
		mesh.bind(opening.depthMesh());
		EXPECT_EQ(spk::services(&engine)->shapeCast.lock()->any(box, start, motion), ShapeCastAnyResult::Miss);
	}

	TEST(ShapeCastIntegrationTest, CapsuleVoxelStairsAllGoldenHeights)
	{
		EngineHeadless engine;
		Entity3D terrain("stairs");
		auto &mesh = terrain.addComponent<MeshCollider>();
		const auto geometry = sparkle_test::shape_cast::voxelStairs();
		mesh.bind(geometry.depthMesh());
		terrain.transform().place({-1.5f, -1.5f, -1.5f});
		engine.addEntity(&terrain);
		const CollisionGeometry::Capsule capsule{{}, 0.25f, 0.5f};
		const Point motion{8, 0, 0};
		for (int step = 0; step <= 12; ++step)
		{
			const float height = 2.875f - 0.25f * step;
			SCOPED_TRACE(height);
			const auto start = Matrix4x4::translation(-4, height, 0);
			const auto report = spk::services(&engine)->shapeCast.lock()->all(capsule, start, motion);
			ASSERT_TRUE(report.unresolved.empty());
			EXPECT_EQ(!report.hits.empty(), height < 2.25f);
			if (!report.hits.empty())
			{
				// Independently sweep against the three solid columns. The
				// source starts outside, so first surface and solid entry agree.
				double first = 1;
				for (int x = 0; x < 3; ++x)
				{
					const CollisionGeometry::Box column{{}, {1, static_cast<float>(x + 1), 3}};
					const auto transform = Matrix4x4::translation(static_cast<float>(x) - 1, -1.5f + 0.5f * static_cast<float>(x + 1), 0);
					const auto expected = cast(capsule, start, column, transform, motion);
					if (expected.hit())
					{
						first = (std::min)(first, expected.time);
					}
				}
				EXPECT_LT(first, 1);
				EXPECT_NEAR(report.hits.front().geometry.time, first, 1e-5);
			}
		}
	}

	TEST(ShapeCastIntegrationTest, ContinuousImpactAgreesWithDiscreteContact)
	{
		EngineHeadless engine;
		Entity3D source("source"), target("target");
		auto &sphere = source.addComponent<SphereCollider>();
		auto &wall = target.addComponent<MeshCollider>();
		wall.bind(wallWithOpening(true));
		source.transform().place({-4, -2, 0});
		engine.addEntity(&source);
		engine.addEntity(&target);
		const auto hit = spk::services(&engine)->shapeCast.lock()->cast(sphere, {8, 0, 0});
		ASSERT_TRUE(hit.unresolved.empty());
		ASSERT_EQ(hit.hits.size(), 1u);
		EXPECT_NEAR(hit.hits.front().geometry.distance, 3.5, 1e-5);
		EXPECT_EQ(sphere.collisionContactCount(), 0u);
		source.transform().move({static_cast<float>(hit.hits.front().geometry.distance - 0.01), 0, 0});
		EXPECT_EQ(sphere.collisionContactCount(), 0u);
		source.transform().move({0.02f, 0, 0});
		EXPECT_EQ(sphere.collisionContactCount(), 1u);
		EXPECT_EQ(wall.collisionContactCount(), 1u);
	}

	TEST(ShapeCastIntegrationTest, DegenerateAndEmptyMeshSurfacesAreIgnored)
	{
		Geometry::Mesh::Builder builder;
		const auto a = builder.addVertex({0, -1, 0});
		const auto b = builder.addVertex({0, 0, 0});
		const auto c = builder.addVertex({0, 1, 0});
		builder.addTriangle(a, b, c);
		const auto degenerate = std::move(builder).build();
		const Geometry::Mesh empty;
		const auto identity = Matrix4x4::identity();
		const auto start = Matrix4x4::translation(-4, 0, 0);
		const CollisionGeometry::Sphere sphere{};
		EXPECT_EQ(cast(sphere, start, degenerate, identity, {8, 0, 0}).status, Status::Miss);
		EXPECT_EQ(cast(sphere, start, empty, identity, {8, 0, 0}).status, Status::Miss);
		EXPECT_EQ(cast(degenerate, start, wallWithOpening(), identity, {8, 0, 0}).status, Status::Miss);
	}
}
