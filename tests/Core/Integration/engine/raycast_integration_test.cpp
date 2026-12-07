#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <random>
#include <vector>

#include "../../../Common/collision/mesh_fixtures.hpp"
#include "collision/chunk_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/model_3d_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "geometry/primitive_mesh.hpp"
#include "system/services.hpp"
#include "voxel/mesher.hpp"

TEST(RaycastIntegrationTest, FiltersTrackLiveCategoriesAndLifecycle)
{
	spk::EngineHeadless engine;
	spk::Entity3D a("near"), b("far");
	auto &nearBox = sparkle_test::collision::addMesh(a, sparkle_test::collision::Box{});
	auto &farBox = sparkle_test::collision::addMesh(b, sparkle_test::collision::Box{});
	a.transform().place({0, 0, -3});
	b.transform().place({0, 0, -6});
	a.setLayers({"raycast-near"});
	b.setLayers({"raycast-far"});
	a.setTags({"raycast-target"});
	b.setTags({"raycast-target"});
	engine.addEntity(&a);
	engine.addEntity(&b);
	const spk::Geometry::Ray ray({}, {0, 0, -1}, 10);
	spk::Geometry::BVH::Filter filter;
	filter.layers = b.layerMask();
	filter.tags = b.tagMask();
	const auto far = spk::services(&engine)->raycast->cast(ray, filter);
	ASSERT_TRUE(far);
	EXPECT_EQ(far->participant.collider, &farBox);
	a.addLayer("raycast-far");
	const auto near = spk::services(&engine)->raycast->cast(ray, filter);
	ASSERT_TRUE(near);
	EXPECT_EQ(near->participant.collider, &nearBox);
	a.removeTag("raycast-target");
	EXPECT_EQ(spk::services(&engine)->raycast->all(ray, filter).size(), 1u);
	b.deactivate();
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray, filter));
	b.activate();
	b.transform().place({3, 0, -6});
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray, filter));
	b.transform().place({0, 0, -6});
	EXPECT_TRUE(spk::services(&engine)->raycast->any(ray, filter));
	engine.removeEntity(&b);
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray, filter));
	engine.addEntity(&b);
	EXPECT_TRUE(spk::services(&engine)->raycast->any(ray, filter));
	filter.layers = spk::CategoryMask{};
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray, filter));
}

TEST(RaycastIntegrationTest, SeededBoxMeshSceneMatchesIndependentExhaustiveReference)
{
	spk::EngineHeadless engine;
	std::vector<std::unique_ptr<spk::Entity3D>> objects;
	std::vector<spk::Vector3> centers;
	std::vector<const spk::Collider *> colliders;
	for (int y = 0; y < 5; ++y)
	{
		for (int x = 0; x < 5; ++x)
		{
			for (int z = 0; z < 5; ++z)
			{
				auto object = std::make_unique<spk::Entity3D>("reference box mesh");
				auto &sphere = sparkle_test::collision::addMesh(*object, sparkle_test::collision::Box{});
				const spk::Vector3 center{2.0f * x - 4, 2.0f * y - 4, -2.0f * z - 2};
				object->transform().place(center);
				engine.addEntity(object.get());
				centers.push_back(center);
				colliders.push_back(&sphere);
				objects.push_back(std::move(object));
			}
		}
	}
	std::mt19937 random(4619);
	std::uniform_real_distribution<float> coordinate(-5, 5);
	for (int i = 0; i < 500; ++i)
	{
		SCOPED_TRACE(i);
		const spk::Vector3 origin{coordinate(random), coordinate(random), 1};
		const spk::Geometry::Ray ray(origin, {0, 0, -1}, 15);
		std::vector<std::pair<double, std::size_t>> reference;
		for (std::size_t j = 0; j < centers.size(); ++j)
		{
			const double dx = static_cast<double>(origin.x) - centers[j].x;
			const double dy = static_cast<double>(origin.y) - centers[j].y;
			if (std::abs(dx) <= 0.5 && std::abs(dy) <= 0.5)
			{
				const double distance = origin.z - centers[j].z - 0.5;
				if (distance >= 0 && distance <= ray.length())
				{
					reference.emplace_back(distance, j);
				}
			}
		}
		std::sort(reference.begin(), reference.end());
		const auto all = spk::services(&engine)->raycast->all(ray);
		ASSERT_EQ(all.size(), reference.size());
		for (std::size_t j = 0; j < all.size(); ++j)
		{
			EXPECT_NEAR(all[j].distance, reference[j].first, 1e-9);
			EXPECT_EQ(all[j].participant.collider, colliders[reference[j].second]);
		}
		const auto closest = spk::services(&engine)->raycast->cast(ray);
		EXPECT_EQ(closest.has_value(), !reference.empty());
		EXPECT_EQ(spk::services(&engine)->raycast->any(ray), !reference.empty());
		if (closest && !reference.empty())
		{
			EXPECT_EQ(closest->participant.collider, colliders[reference.front().second]);
		}
	}
}

TEST(RaycastIntegrationTest, ArticulatedPartMovesIntoRayWithoutCollisionEvents)
{
	spk::Model3D::Blueprint::Builder builder;
	auto &root = builder.setRoot<spk::Model3D::Blueprint::Element>("root");
	root.addAttachmentPoint("joint", {});
	auto &arm = root.attach<spk::Model3D::Blueprint::Element>("joint", "arm");
	arm.addCollisionGeometry(spk::Geometry::Primitives::box({0, -1, 0}, {0.4f, 0.4f, 0.4f}));
	spk::Model3D::ObjectHeadless model(builder.build());
	spk::EngineHeadless engine;
	spk::Entity3D entity("character");
	auto &collider = entity.addComponent<spk::Model3DCollider>();
	collider.bind(&model);
	engine.addEntity(&entity);
	int events = 0;
	auto contact = collider.OnContact().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &) {
		++events;
	});
	auto penetration = collider.OnPenetration().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &) {
		++events;
	});
	const spk::Geometry::Ray ray({1, 0, 3}, {0, 0, -1}, 6);
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray));
	model.attachment("root", "joint").setRotation(spk::Vector3{0, 0, 90});
	const auto hit = spk::services(&engine)->raycast->cast(ray);
	ASSERT_TRUE(hit);
	EXPECT_EQ(hit->participant.elementName, "arm");
	EXPECT_EQ(hit->participant.collider, &collider);
	EXPECT_NEAR(hit->distance, 2.8, 1e-5);
	EXPECT_EQ(events, 0);
	model.attachment("root", "joint").setRotation(spk::Vector3{});
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray));
}

TEST(RaycastIntegrationTest, VoxelMeshUsesGeometryRatherThanTransparencyOrBounds)
{
	spk::Voxel::Shape::Builder shapeBuilder;
	shapeBuilder.addFromJSON(spk::JSON::Value::loadFromFile(std::filesystem::path(SPARKLE_VOXEL_SHAPES_DIR) / "cube.json"));
	const auto shape = shapeBuilder.build();
	spk::Voxel::Definition::SlotMapping mapping;
	for (const auto &slot : shape.slots())
	{
		mapping.emplace(slot.name, spk::Voxel::Definition::Slot{"glass", 0.5f});
	}
	spk::Voxel::Definition::Registry::Builder registry;
	registry.add(1, spk::Voxel::Definition(shape, std::move(mapping)));
	spk::Voxel::Volume::Builder volume({3, 1, 1});
	volume.set({0, 0, 0}, 1, spk::Voxel::Shape::HorizontalOrientation::XPositive, spk::Voxel::Shape::VerticalOrientation::YPositive);
	volume.set({2, 0, 0}, 1, spk::Voxel::Shape::HorizontalOrientation::XPositive, spk::Voxel::Shape::VerticalOrientation::YPositive);
	const auto geometry = spk::Voxel::Mesher{}.bake(volume.build(), registry.build());
	const auto surface = spk::Geometry::Mesh::optimizedFrom(geometry.transparentMesh(), [](const auto &vertex) {
		return vertex.position;
	});
	ASSERT_GT(surface.indexCount(), 0u);
	spk::EngineHeadless engine;
	spk::Entity3D entity("voxel chunk");
	auto &collider = entity.addComponent<spk::MeshCollider>();
	collider.bind(surface);
	engine.addEntity(&entity);
	const auto bounds = surface.bounds();
	const auto center = bounds.center();
	const float start = bounds.maximum.z + 2;
	const float left = bounds.minimum.x + 0.5f;
	const float right = bounds.maximum.x - 0.5f;
	for (const float x : {left, right})
	{
		const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({x, center.y, start}, {0, 0, -1}, 5));
		ASSERT_TRUE(hit);
		EXPECT_EQ(hit->participant.collider, &collider);
		EXPECT_NEAR(hit->distance, 2, 1e-5);
	}
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({center.x, center.y, start}, {0, 0, -1}, 5)));
}

TEST(ChunkColliderRaycastIntegrationTest, VoxelMeshUsesGeometryRatherThanTransparencyOrBounds)
{
	spk::Voxel::Shape::Builder shapeBuilder;
	shapeBuilder.addFromJSON(spk::JSON::Value::loadFromFile(std::filesystem::path(SPARKLE_VOXEL_SHAPES_DIR) / "cube.json"));
	const auto shape = shapeBuilder.build();
	spk::Voxel::Definition::SlotMapping mapping;
	for (const auto &slot : shape.slots())
	{
		mapping.emplace(slot.name, spk::Voxel::Definition::Slot{"glass", 0.5f});
	}
	spk::Voxel::Definition::Registry::Builder registry;
	registry.add(1, spk::Voxel::Definition(shape, std::move(mapping)));
	spk::Voxel::Volume::Builder volume({3, 1, 1});
	volume.set({0, 0, 0}, 1, spk::Voxel::Shape::HorizontalOrientation::XPositive, spk::Voxel::Shape::VerticalOrientation::YPositive);
	volume.set({2, 0, 0}, 1, spk::Voxel::Shape::HorizontalOrientation::XPositive, spk::Voxel::Shape::VerticalOrientation::YPositive);
	const auto geometry = spk::Voxel::Mesher{}.bake(volume.build(), registry.build());
	const auto surface = spk::Geometry::Mesh::optimizedFrom(geometry.transparentMesh(), [](const auto &vertex) {
		return vertex.position;
	});
	ASSERT_GT(surface.indexCount(), 0u);
	spk::EngineHeadless engine;
	spk::Entity3D entity("voxel chunk");
	auto &collider = entity.addComponent<spk::ChunkCollider>();
	collider.bind(surface);
	engine.addEntity(&entity);
	const auto bounds = surface.bounds();
	const auto center = bounds.center();
	const float start = bounds.maximum.z + 2;
	const float left = bounds.minimum.x + 0.5f;
	const float right = bounds.maximum.x - 0.5f;
	for (const float x : {left, right})
	{
		const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({x, center.y, start}, {0, 0, -1}, 5));
		ASSERT_TRUE(hit);
		EXPECT_EQ(hit->participant.collider, &collider);
		EXPECT_NEAR(hit->distance, 2, 1e-5);
	}
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({center.x, center.y, start}, {0, 0, -1}, 5)));
	collider.unbind();
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({left, center.y, start}, {0, 0, -1}, 5)));
}

TEST(RaycastIntegrationTest, EmptySceneAndStableTies)
{
	spk::EngineHeadless engine;
	const spk::Geometry::Ray ray({}, {0, 0, -1}, 10);
	EXPECT_FALSE(spk::services(&engine)->raycast->cast(ray));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(ray));
	EXPECT_TRUE(spk::services(&engine)->raycast->all(ray).empty());
	spk::Entity3D first("first"), second("second");
	sparkle_test::collision::addMesh(first, sparkle_test::collision::Box{});
	sparkle_test::collision::addMesh(second, sparkle_test::collision::Box{});
	first.transform().place({0, 0, -5});
	second.transform().place({0, 0, -5});
	engine.addEntity(&second);
	engine.addEntity(&first);
	const auto all = spk::services(&engine)->raycast->all(ray);
	ASSERT_EQ(all.size(), 2u);
	EXPECT_EQ(all[0].distance, all[1].distance);
	EXPECT_LT(all[0].participant.colliderId, all[1].participant.colliderId);
	const auto closest = spk::services(&engine)->raycast->cast(ray);
	ASSERT_TRUE(closest);
	EXPECT_EQ(closest->participant.colliderId, all[0].participant.colliderId);
}
