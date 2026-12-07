#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <vector>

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
	auto &nearBox = a.addComponent<spk::MeshCollider>();
	auto &farBox = b.addComponent<spk::MeshCollider>();
	const auto box = spk::Geometry::Primitives::cube({}, 1);
	nearBox.bind(box);
	farBox.bind(box);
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

TEST(RaycastIntegrationTest, SeededSphereSceneMatchesIndependentExhaustiveReference)
{
	spk::EngineHeadless engine;
	std::vector<std::unique_ptr<spk::Entity3D>> objects;
	std::vector<spk::Vector3> centers;
	std::vector<const spk::Collider *> colliders;
	const auto mesh = spk::Geometry::Primitives::sphere({}, 0.5f);
	for (int y = 0; y < 5; ++y)
	{
		for (int x = 0; x < 5; ++x)
		{
			for (int z = 0; z < 5; ++z)
			{
				auto object = std::make_unique<spk::Entity3D>("reference sphere");
				auto &sphere = object->addComponent<spk::MeshCollider>();
				sphere.bind(mesh);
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
			// Independent exhaustive reference: intersect the ray with the
			// projected triangles of the actual faceted surface, not a sphere.
			if (std::abs(dx) > 0.5 || std::abs(dy) > 0.5)
			{
				continue;
			}
			std::optional<double> nearest;
			const auto vertices = mesh.vertices();
			const auto indices = mesh.indices();
			for (std::size_t k = 0; k < indices.size(); k += 3)
			{
				const spk::TVector3<double> a(vertices[indices[k]]);
				const spk::TVector3<double> b(vertices[indices[k + 1]]);
				const spk::TVector3<double> c(vertices[indices[k + 2]]);
				const auto ab = b - a;
				const auto ac = c - a;
				const double determinant = ab.x * ac.y - ab.y * ac.x;
				if (std::abs(determinant) < 1e-15)
				{
					continue;
				}
				const double x = dx - a.x;
				const double y = dy - a.y;
				const double u = (x * ac.y - y * ac.x) / determinant;
				const double v = (ab.x * y - ab.y * x) / determinant;
				if (u < 0 || v < 0 || u + v > 1)
				{
					continue;
				}
				const double distance = origin.z - centers[j].z - (a.z + u * ab.z + v * ac.z);
				if (distance >= 0 && distance <= ray.length() && (!nearest || distance < *nearest))
				{
					nearest = distance;
				}
			}
			if (nearest)
			{
				reference.emplace_back(*nearest, j);
			}
		}
		std::sort(reference.begin(), reference.end());
		const auto all = spk::services(&engine)->raycast->all(ray);
		ASSERT_EQ(all.size(), reference.size());
		for (std::size_t j = 0; j < all.size(); ++j)
		{
			EXPECT_NEAR(all[j].distance, reference[j].first, 1e-6);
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
	const auto box = spk::Geometry::Primitives::cube({}, 1);
	first.addComponent<spk::MeshCollider>().bind(box);
	second.addComponent<spk::MeshCollider>().bind(box);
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

TEST(RaycastIntegrationTest, NearestAndAllAgreeOnClosedDistanceLimit)
{
	spk::EngineHeadless engine;
	spk::Entity3D first("first"), second("second"), far("far");
	const auto box = spk::Geometry::Primitives::cube({}, 1);
	first.addComponent<spk::MeshCollider>().bind(box);
	second.addComponent<spk::MeshCollider>().bind(box);
	far.addComponent<spk::MeshCollider>().bind(box);
	first.transform().place({0, 0, -5});
	second.transform().place({0, 0, -5});
	far.transform().place({0, 0, -8});
	engine.addEntity(&far);
	engine.addEntity(&second);
	engine.addEntity(&first);
	const auto service = spk::services(&engine)->raycast;
	for (const double length : {4.5, 10.0})
	{
		const spk::Geometry::Ray ray({}, {0, 0, -1}, length);
		const auto all = service->all(ray);
		ASSERT_EQ(all.size(), length == 4.5 ? 2u : 3u);
		const auto closest = service->cast(ray);
		ASSERT_TRUE(closest);
		EXPECT_EQ(closest->participant.colliderId, all.front().participant.colliderId);
		EXPECT_EQ(closest->distance, 4.5);
		EXPECT_EQ(all[0].distance, all[1].distance);
		EXPECT_TRUE(service->any(ray));
	}
}
