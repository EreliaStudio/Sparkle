#include <gtest/gtest.h>

#include <filesystem>
#include <utility>

#include "voxel/mesher.hpp"

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/chunk_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/model_3d_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "geometry/mesh_bvh.hpp"

namespace
{
	spk::Geometry::Mesh triangles(std::size_t count)
	{
		spk::Geometry::Mesh::Builder builder;
		for (std::size_t i = 0; i < count; ++i)
		{
			const float x = static_cast<float>(i) * 4;
			const auto a = builder.addVertex({x, 0, 0});
			const auto b = builder.addVertex({x + 2, 0, 0});
			const auto c = builder.addVertex({x, 2, 0});
			builder.addTriangle(a, b, c);
		}
		return std::move(builder).build();
	}

	template <typename T, typename TMeshCollider = spk::MeshCollider>
	void exercisePrimitive(std::size_t count)
	{
		spk::EngineHeadless engine;
		spk::Entity3D left("mesh"), right("primitive");
		auto &mesh = left.addComponent<TMeshCollider>();
		auto &primitive = right.addComponent<T>();
		mesh.bind(triangles(count));
		right.transform().place({0.25f, 0.25f, 2});
		engine.addEntity(&left);
		engine.addEntity(&right);
		EXPECT_EQ(mesh.collisionContactCount(), 0u);
		right.transform().place({0.25f, 0.25f, 0.5f});
		EXPECT_EQ(mesh.collisionContactCount(), 1u);
		EXPECT_EQ(primitive.collisionContactCount(), 1u);
		right.transform().place({1.9f, 1.9f, 0});
		EXPECT_EQ(mesh.aabbContactCount(), 1u);
		EXPECT_EQ(mesh.collisionContactCount(), 0u);
		right.transform().place({0.25f, 0.25f, 0});
		EXPECT_EQ(mesh.collisionContactCount(), 1u);
		mesh.unbind();
		EXPECT_EQ(mesh.aabbContactCount(), 0u);
		EXPECT_EQ(primitive.collisionContactCount(), 0u);
	}
}

TEST(MeshContactTest, PrimitivePairsDirectAndHierarchical)
{
	for (const auto count : {1u, 64u})
	{
		exercisePrimitive<spk::BoxCollider>(count);
		exercisePrimitive<spk::SphereCollider>(count);
		exercisePrimitive<spk::CapsuleCollider>(count);
	}
}

TEST(ChunkColliderTest, PrimitivePairsDirectAndHierarchical)
{
	for (const auto count : {1u, 64u})
	{
		exercisePrimitive<spk::BoxCollider, spk::ChunkCollider>(count);
		exercisePrimitive<spk::SphereCollider, spk::ChunkCollider>(count);
		exercisePrimitive<spk::CapsuleCollider, spk::ChunkCollider>(count);
	}
}

TEST(MeshContactTest, CoplanarMeshPairsReciprocalEventsAndReplacement)
{
	for (const auto count : {1u, 64u})
	{
		spk::EngineHeadless engine;
		spk::Entity3D left("left"), right("right");
		auto &a = left.addComponent<spk::MeshCollider>();
		auto &b = right.addComponent<spk::MeshCollider>();
		const auto shared = triangles(count);
		a.bind(shared);
		b.bind(shared);
		right.transform().place({0, 0, 1});
		engine.addEntity(&left);
		engine.addEntity(&right);
		int enters = 0, exits = 0;
		auto enter = a.OnContact().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &hit) {
			EXPECT_EQ(hit.other.collider, &b);
			++enters;
		});
		auto exit = a.OnContact().subscribe(spk::Collision::Status::Exit, [&](const spk::CollisionHit &) {
			++exits;
		});
		right.transform().place({1, 1, 0});
		EXPECT_EQ(a.collisionContactCount(), 1u);
		EXPECT_EQ(b.collisionContactCount(), 1u);
		EXPECT_EQ(enters, 1);
		right.transform().place({0, 0, 0});
		EXPECT_EQ(enters, 1);
		right.transform().place({0, 1.5f, 0});
		EXPECT_EQ(a.collisionContactCount(), 1u);
		right.transform().place({1.5f, 1.5f, 0});
		EXPECT_EQ(a.aabbContactCount(), 1u);
		EXPECT_EQ(a.collisionContactCount(), 0u);
		EXPECT_EQ(exits, 1);
		right.transform().place({0, 0, 0});
		b.bind(triangles(0));
		EXPECT_EQ(a.collisionContactCount(), 0u);
		EXPECT_EQ(exits, 2);
	}
}

TEST(ChunkColliderTest, CoplanarMeshPairsReciprocalEventsAndReplacement)
{
	for (const auto count : {1u, 64u})
	{
		spk::EngineHeadless engine;
		spk::Entity3D left("left"), right("right");
		auto &a = left.addComponent<spk::ChunkCollider>();
		auto &b = right.addComponent<spk::MeshCollider>();
		const auto shared = triangles(count);
		a.bind(shared);
		b.bind(shared);
		right.transform().place({0, 0, 1});
		engine.addEntity(&left);
		engine.addEntity(&right);
		int enters = 0, exits = 0;
		auto enter = a.OnContact().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &hit) {
			EXPECT_EQ(hit.other.collider, &b);
			++enters;
		});
		auto exit = a.OnContact().subscribe(spk::Collision::Status::Exit, [&](const spk::CollisionHit &) {
			++exits;
		});
		right.transform().place({1, 1, 0});
		EXPECT_EQ(a.collisionContactCount(), 1u);
		EXPECT_EQ(b.collisionContactCount(), 1u);
		EXPECT_EQ(enters, 1);
		right.transform().place({0, 0, 0});
		EXPECT_EQ(enters, 1);
		right.transform().place({0, 1.5f, 0});
		EXPECT_EQ(a.collisionContactCount(), 1u);
		right.transform().place({1.5f, 1.5f, 0});
		EXPECT_EQ(a.aabbContactCount(), 1u);
		EXPECT_EQ(a.collisionContactCount(), 0u);
		EXPECT_EQ(exits, 1);
		right.transform().place({0, 0, 0});
		b.bind(triangles(0));
		EXPECT_EQ(a.collisionContactCount(), 0u);
		EXPECT_EQ(exits, 2);
	}
}

TEST(MeshContactTest, ModelElementAcceptsGeometryMeshDirectly)
{
	spk::Model3D::Blueprint::Builder builder;
	auto &element = builder.setRoot<spk::Model3D::Blueprint::Element>("surface");
	const auto geometry = triangles(64);
	element.addCollisionGeometry(geometry);
	spk::Model3D::ObjectHeadless model(builder.build());
	spk::EngineHeadless engine;
	spk::Entity3D left("model"), right("sphere");
	auto &a = left.addComponent<spk::Model3DCollider>();
	auto &b = right.addComponent<spk::SphereCollider>();
	a.bind(&model);
	right.transform().place({0.25f, 0.25f, 2});
	engine.addEntity(&left);
	engine.addEntity(&right);
	int entered = 0;
	auto enter = a.element("surface").OnContact().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &hit) {
		EXPECT_EQ(hit.self.elementName, "surface");
		EXPECT_EQ(hit.self.geometryIndex, 0u);
		++entered;
	});
	right.transform().place({0.25f, 0.25f, 0});
	EXPECT_EQ(entered, 1);
	EXPECT_EQ(a.collisionContactCount(), 1u);
	EXPECT_EQ(b.collisionContactCount(), 1u);
	a.bind(nullptr);
	EXPECT_EQ(b.collisionContactCount(), 0u);
}

TEST(MeshContactTest, TransparentVoxelGeometryCanBePhysicallySolid)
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
	spk::Voxel::Volume::Builder volume({1, 1, 1});
	volume.set({0, 0, 0}, 1, spk::Voxel::Shape::HorizontalOrientation::XPositive, spk::Voxel::Shape::VerticalOrientation::YPositive);
	const auto geometry = spk::Voxel::Mesher{}.bake(volume.build(), registry.build());
	const auto surface = spk::Geometry::Mesh::optimizedFrom(geometry.transparentMesh(), [](const auto &vertex) {
		return vertex.position;
	});
	ASSERT_GT(surface.indexCount(), 0u);
	spk::EngineHeadless engine;
	spk::Entity3D left("voxel"), right("sphere");
	auto &mesh = left.addComponent<spk::MeshCollider>();
	auto &sphere = right.addComponent<spk::SphereCollider>();
	mesh.bind(surface);
	sphere.setRadius(0.125f);
	const auto bounds = surface.bounds();
	const auto center = bounds.center();
	right.transform().place(center);
	engine.addEntity(&left);
	engine.addEntity(&right);
	EXPECT_EQ(mesh.aabbContactCount(), 1u);
	EXPECT_EQ(mesh.collisionContactCount(), 0u);
	right.transform().place({bounds.maximum.x, center.y, center.z});
	EXPECT_EQ(mesh.collisionContactCount(), 1u);
	EXPECT_EQ(sphere.collisionContactCount(), 1u);
}

TEST(MeshContactTest, LocalDegenerateTriangleDoesNotCreateAnExactContact)
{
	spk::Geometry::Mesh::Builder builder;
	const auto a = builder.addVertex({0, 0, 0});
	const auto b = builder.addVertex({1, 0, 0});
	const auto c = builder.addVertex({2, 0, 0});
	builder.addTriangle(a, b, c);
	spk::EngineHeadless engine;
	spk::Entity3D left("degenerate"), right("sphere");
	auto &mesh = left.addComponent<spk::MeshCollider>();
	auto &sphere = right.addComponent<spk::SphereCollider>();
	mesh.bind(std::move(builder).build());
	right.transform().place({1, 0, 0});
	engine.addEntity(&left);
	engine.addEntity(&right);
	EXPECT_EQ(mesh.aabbContactCount(), 1u);
	EXPECT_EQ(mesh.collisionContactCount(), 0u);
	EXPECT_EQ(sphere.collisionContactCount(), 0u);
}

TEST(MeshContactTest, ExplicitAccelerationRemainsAvailableForExpertCallers)
{
	spk::Geometry::MeshBVH::Builder builder;
	builder.setMesh(triangles(64));
	builder.setTrianglePerLeaf(4);
	const auto index = std::move(builder).build();
	spk::EngineHeadless engine;
	spk::Entity3D left("mesh"), right("sphere");
	auto &mesh = left.addComponent<spk::MeshCollider>();
	auto &sphere = right.addComponent<spk::SphereCollider>();
	mesh.bind(index);
	right.transform().place({0.25f, 0.25f, 2});
	engine.addEntity(&left);
	engine.addEntity(&right);
	right.transform().place({0.25f, 0.25f, 0});
	EXPECT_EQ(mesh.collisionContactCount(), 1u);
	EXPECT_EQ(sphere.collisionContactCount(), 1u);
}

TEST(MeshContactTest, PersistentTriangleHintIsRevalidatedAcrossReciprocalMotionAndRebind)
{
	spk::EngineHeadless engine;
	spk::Entity3D left("moving"), right("target");
	auto &a = left.addComponent<spk::MeshCollider>();
	auto &b = right.addComponent<spk::MeshCollider>();
	a.bind(triangles(1));
	b.bind(triangles(64));
	left.transform().place({252, 0, 0});
	engine.addEntity(&left);
	engine.addEntity(&right);
	ASSERT_EQ(a.contactCount(), 1u);
	ASSERT_EQ(b.contactCount(), 1u);
	int exits = 0, entries = 0;
	auto enter = a.OnContact().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &) {
		++entries;
	});
	auto exit = a.OnContact().subscribe(spk::Collision::Status::Exit, [&](const spk::CollisionHit &) {
		++exits;
	});
	left.transform().place({252, 0.25f, 0});
	right.transform().place({0, 0.125f, 0});
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);
	EXPECT_EQ(entries, 0);
	EXPECT_EQ(exits, 0);
	left.transform().place({248, 0.25f, 0});
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);
	EXPECT_EQ(entries, 0);
	EXPECT_EQ(exits, 0);
	spk::Geometry::Mesh::Builder replacement;
	const auto i = replacement.addVertex({248, 0, 0});
	const auto j = replacement.addVertex({250, 0, 0});
	const auto k = replacement.addVertex({248, 2, 0});
	replacement.addTriangle(i, j, k);
	b.bind(std::move(replacement).build());
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);
	EXPECT_EQ(entries, 0);
	EXPECT_EQ(exits, 0);
	b.bind(triangles(1));
	EXPECT_EQ(a.contactCount(), 0u);
	EXPECT_EQ(b.contactCount(), 0u);
	EXPECT_EQ(exits, 1);
	b.bind(triangles(64));
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);
	EXPECT_EQ(entries, 1);
	left.transform().place({248, 1.99f, 0});
	EXPECT_EQ(a.contactCount(), 1u);
	left.transform().place({249.99f, 1.99f, 0});
	EXPECT_EQ(a.aabbContactCount(), 1u);
	EXPECT_EQ(a.contactCount(), 0u);
	EXPECT_EQ(b.contactCount(), 0u);
	EXPECT_EQ(exits, 2);
}

TEST(MeshContactTest, EarlierAABBCallbackMaySubscribeToLaterContactEvent)
{
	spk::EngineHeadless engine;
	spk::Entity3D left("left"), right("right");
	auto &a = left.addComponent<spk::MeshCollider>();
	auto &b = right.addComponent<spk::MeshCollider>();
	a.bind(triangles(1));
	b.bind(triangles(1));
	right.transform().place({0, 0, 1});
	engine.addEntity(&left);
	engine.addEntity(&right);
	spk::Collider::ContactContract late;
	int entered = 0;
	auto broad = b.OnAABBIntersect().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &) {
		late = a.OnContact().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &) {
			++entered;
		});
	});
	right.transform().place({0, 0, 0});
	EXPECT_EQ(entered, 1);
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);
}

TEST(MeshContactTest, EdgeCrossingsAndOverlappingBoundsWithoutIntersection)
{
	spk::EngineHeadless engine;
	spk::Entity3D left("left"), right("right");
	auto &a = left.addComponent<spk::MeshCollider>();
	auto &b = right.addComponent<spk::MeshCollider>();
	const auto makeTriangle = [](const spk::Vector3 &p, const spk::Vector3 &q, const spk::Vector3 &r) {
		spk::Geometry::Mesh::Builder builder;
		const auto i = builder.addVertex(p);
		const auto j = builder.addVertex(q);
		const auto k = builder.addVertex(r);
		builder.addTriangle(i, j, k);
		return std::move(builder).build();
	};
	a.bind(makeTriangle({0, 0, 0}, {2, 0, 0}, {0, 2, 0}));
	b.bind(makeTriangle({1.25f, 1.25f, 0}, {3.25f, 1.25f, 0}, {1.25f, 3.25f, 0}));
	engine.addEntity(&left);
	engine.addEntity(&right);
	EXPECT_EQ(a.aabbContactCount(), 1u);
	EXPECT_EQ(a.collisionContactCount(), 0u);
	// A non-coplanar edge pierces the interior of the first triangle.
	b.bind(makeTriangle({0.5f, 0.5f, -1}, {0.5f, 0.5f, 1}, {3, 3, 1}));
	EXPECT_EQ(a.collisionContactCount(), 1u);
	EXPECT_EQ(b.collisionContactCount(), 1u);
	// Coplanar crossing edges, with no vertex of either triangle inside the other.
	a.bind(makeTriangle({-2, -1, 0}, {2, -1, 0}, {0, 2, 0}));
	b.bind(makeTriangle({-2, 1, 0}, {2, 1, 0}, {0, -2, 0}));
	EXPECT_EQ(a.collisionContactCount(), 1u);
	EXPECT_EQ(b.collisionContactCount(), 1u);
	right.transform().place({0, 0, 1});
	EXPECT_EQ(a.collisionContactCount(), 0u);
	EXPECT_EQ(b.collisionContactCount(), 0u);
}
