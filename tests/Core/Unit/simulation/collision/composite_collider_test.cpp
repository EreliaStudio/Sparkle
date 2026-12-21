#include <gtest/gtest.h>

#include <stdexcept>

#include "geometry/primitive_mesh.hpp"
#include "simulation/collision/composite_collider.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/collision/spatial_query_services.hpp"
#include "simulation/services.hpp"
#include "simulation/simulation.hpp"

TEST(CompositeColliderTest, EmptyPartsAndNegativeBoundsUseOneWorldLeaf)
{
	spk::Simulation engine;
	spk::Entity3D entity("composite");
	auto &collider = entity.addComponent<spk::CompositeCollider>();
	engine.addEntity(&entity);
	const auto service = spk::services(&engine)->colliders;
	EXPECT_EQ(service->count(), 0u);
	const auto empty = collider.addMesh({});
	EXPECT_EQ(service->count(), 0u);
	const auto cube = spk::Geometry::Primitives::cube({}, 2);
	const auto first = collider.addMesh(cube, spk::Matrix4x4::translation(-5, -5, -5));
	const auto second = collider.addMesh(cube, spk::Matrix4x4::translation(-10, -5, -5));
	EXPECT_EQ(service->count(), 1u);
	EXPECT_EQ(collider.meshCount(), 3u);
	EXPECT_EQ(collider.boundingBox(), (spk::Geometry::AxisAlignedBox{{-11, -6, -6}, {-4, -4, -4}}));
	EXPECT_EQ(&collider.mesh(first).content(), &collider.mesh(second).content());
	collider.removeMesh(second);
	EXPECT_EQ(collider.boundingBox(), (spk::Geometry::AxisAlignedBox{{-6, -6, -6}, {-4, -4, -4}}));
	EXPECT_THROW((void)collider.mesh(second), std::out_of_range);
	collider.setMesh(first, {});
	EXPECT_EQ(service->count(), 0u);
	collider.setMesh(empty, cube);
	EXPECT_EQ(service->count(), 1u);
	collider.clear();
	EXPECT_EQ(service->count(), 0u);
	EXPECT_GT(collider.addMesh(cube), second);
}

TEST(CompositeColliderTest, ChildAndParentTransformsUpdateRayAndPreserveIdentity)
{
	spk::Simulation engine;
	spk::Entity3D parent("parent"), entity("composite", &parent);
	auto &collider = entity.addComponent<spk::CompositeCollider>();
	const auto cube = spk::Geometry::Primitives::cube({}, 1);
	const auto first = collider.addMesh(cube, spk::Matrix4x4::translation(0, 0, -4));
	const auto second = collider.addMesh(cube, spk::Matrix4x4::translation(0, 0, -2));
	engine.addEntity(&parent);
	const auto raycast = spk::services(&engine)->raycast;
	const spk::Geometry::Ray ray({}, {0, 0, -1}, 10);
	auto hits = raycast->all(ray);
	ASSERT_EQ(hits.size(), 2u);
	EXPECT_EQ(hits[0].participant.geometryIndex, second);
	EXPECT_EQ(hits[1].participant.geometryIndex, first);
	EXPECT_DOUBLE_EQ(hits[0].distance, 1.5);
	collider.setTransform(second, spk::Matrix4x4::translation(4, 0, -2));
	hits = raycast->all(ray);
	ASSERT_EQ(hits.size(), 1u);
	EXPECT_EQ(hits[0].participant.geometryIndex, first);
	parent.transform().place({4, 0, 0});
	EXPECT_FALSE(raycast->any(ray));
	parent.transform().place({});
	collider.removeMesh(first);
	EXPECT_FALSE(raycast->any(ray));
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
}

TEST(CompositeColliderTest, UnionBoundsDoNotCreateSurfaceHitsInGap)
{
	spk::Simulation engine;
	spk::Entity3D entity("composite"), probe("probe");
	auto &composite = entity.addComponent<spk::CompositeCollider>();
	const auto cube = spk::Geometry::Primitives::cube({}, 2);
	(void)composite.addMesh(cube, spk::Matrix4x4::translation(-3, 0, 0));
	(void)composite.addMesh(cube, spk::Matrix4x4::translation(3, 0, 0));
	auto &source = probe.addComponent<spk::MeshCollider>();
	source.bind(spk::Geometry::Primitives::cube({}, 1));
	engine.addEntity(&entity);
	engine.addEntity(&probe);
	ASSERT_TRUE(composite.boundingBox().overlaps(source.boundingBox()));
	const auto intersection = spk::services(&engine)->intersection;
	EXPECT_FALSE(intersection->intersects(composite, source));
	EXPECT_FALSE(intersection->any(source));
	probe.transform().place({2, 0, 0});
	EXPECT_TRUE(intersection->intersects(composite, source));
	EXPECT_TRUE(intersection->intersects(source, composite));
	EXPECT_TRUE(intersection->any(source));
	EXPECT_FALSE(intersection->any(source, {}, &entity));
}
