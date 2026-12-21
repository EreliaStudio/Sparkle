#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "simulation/collision/composite_collider.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/collision/spatial_query_services.hpp"
#include "simulation/services.hpp"
#include "simulation/simulation.hpp"

namespace
{
	using namespace spk;

	Geometry::Mesh triangle(Vector3 a, Vector3 b, Vector3 c)
	{
		Geometry::Mesh::Builder builder;
		const auto first = builder.addVertex(a);
		const auto second = builder.addVertex(b);
		const auto third = builder.addVertex(c);
		builder.addTriangle(first, second, third);
		return std::move(builder).build();
	}

	Geometry::Mesh wall()
	{
		return triangle({0, -2, -2}, {0, 2, -2}, {0, 0, 2});
	}
}

TEST(MeshOnlyShapeCastTest, CompositeEarliestImpactUsesActualMeshAndDoesNotMutateSource)
{
	Simulation engine;
	Entity3D moving("moving"), obstacle("obstacle");
	auto &source = moving.addComponent<CompositeCollider>();
	const auto face = triangle({0, -0.25f, -0.25f}, {0, 0.25f, -0.25f}, {0, 0, 0.25f});
	const auto far = source.addMesh(face, Matrix4x4::translation(-4, 0, 0));
	const auto near = source.addMesh(face, Matrix4x4::translation(-2, 0, 0));
	auto &target = obstacle.addComponent<MeshCollider>();
	target.bind(wall());
	engine.addEntity(&moving);
	engine.addEntity(&obstacle);
	const auto before = moving.transform().modelMatrix();
	const auto bounds = source.boundingBox();
	const auto service = services(&engine)->shapeCast;
	const auto report = service->all(source, {8, 0, 0});
	ASSERT_TRUE(report.unresolved.empty());
	ASSERT_EQ(report.hits.size(), 2u);
	EXPECT_EQ(report.hits[0].moving.geometryIndex, near);
	EXPECT_EQ(report.hits[1].moving.geometryIndex, far);
	EXPECT_NEAR(report.hits[0].geometry.time, 0.25, 1e-9);
	EXPECT_NEAR(report.hits[1].geometry.time, 0.5, 1e-9);
	const auto closest = service->cast(source, {8, 0, 0});
	ASSERT_TRUE(closest.unresolved.empty());
	ASSERT_EQ(closest.hits.size(), 1u);
	EXPECT_EQ(closest.hits.front().moving.geometryIndex, near);
	EXPECT_EQ(service->any(source, {8, 0, 0}), ShapeCastAnyResult::Hit);
	EXPECT_EQ(service->any(source, {-8, 0, 0}), ShapeCastAnyResult::Miss);
	EXPECT_EQ(moving.transform().modelMatrix(), before);
	EXPECT_EQ(source.boundingBox(), bounds);
	EXPECT_EQ(services(&engine)->colliders->count(), 2u);
}

TEST(MeshOnlyShapeCastTest, RotationIntersectsBetweenSeparatedEndpoints)
{
	Simulation engine;
	Entity3D moving("moving"), obstacle("obstacle");
	auto &source = moving.addComponent<MeshCollider>();
	auto &target = obstacle.addComponent<MeshCollider>();
	source.bind(triangle({2, 0, 0}, {3, 0, 0}, {2, 0, 1}));
	target.bind(triangle({0, 0, -1}, {0, 5, -1}, {0, 0, 5}));
	engine.addEntity(&moving);
	engine.addEntity(&obstacle);
	const ShapeCasting::Motion motion{.rotation = {0, 0, std::numbers::pi_v<double>}};
	const auto service = services(&engine)->shapeCast;
	const auto report = service->castMotion(source, motion);
	ASSERT_TRUE(report.unresolved.empty());
	ASSERT_EQ(report.hits.size(), 1u);
	EXPECT_NEAR(report.hits.front().geometry.time, 0.5, 1e-5);
	EXPECT_EQ(report.hits.front().participant.collider, &target);
	EXPECT_EQ(service->any(source, {}), ShapeCastAnyResult::Miss);
}

TEST(MeshOnlyShapeCastTest, TranslationAndRotationAreBothRequired)
{
	Simulation engine;
	Entity3D moving("moving"), obstacle("obstacle");
	auto &source = moving.addComponent<MeshCollider>();
	auto &target = obstacle.addComponent<MeshCollider>();
	source.bind(triangle({2, 0, 0}, {3, 0, 0}, {2, 0, 1}));
	target.bind(triangle({0, 0, 1.5f}, {0, 5, 1.5f}, {0, 0, 5.5f}));
	engine.addEntity(&moving);
	engine.addEntity(&obstacle);
	const ShapeCasting::Motion motion{.translation = {0, 0, 4}, .rotation = {0, 0, std::numbers::pi_v<double>}};
	const auto service = services(&engine)->shapeCast;
	EXPECT_EQ(service->any(source, motion.translation), ShapeCastAnyResult::Miss);
	EXPECT_EQ(service->anyMotion(source, {.rotation = motion.rotation}), ShapeCastAnyResult::Miss);
	const auto report = service->castMotion(source, motion);
	ASSERT_TRUE(report.unresolved.empty());
	ASSERT_EQ(report.hits.size(), 1u);
	EXPECT_NEAR(report.hits.front().geometry.time, 0.5, 1e-5);
}

TEST(MeshOnlyShapeCastTest, EarlierTriangleStillWinsAfterFirstConfirmedImpact)
{
	Simulation engine;
	Entity3D moving("moving"), obstacle("obstacle");
	auto &source = moving.addComponent<MeshCollider>();
	source.bind(triangle({0, -0.25f, -0.25f}, {0, 0.25f, -0.25f}, {0, 0, 0.25f}));
	Geometry::Mesh::Builder builder;
	const auto addFace = [&](float x, float y) {
		const auto a = builder.addVertex({x, y - 2, -2});
		const auto b = builder.addVertex({x, y + 2, -2});
		const auto c = builder.addVertex({x, y, 2});
		builder.addTriangle(a, b, c);
	};
	addFace(5, 0);
	addFace(1, 10); // Earlier AABB entry, but not a surface impact.
	addFace(3, 0);
	obstacle.addComponent<MeshCollider>().bind(std::move(builder).build());
	engine.addEntity(&moving);
	engine.addEntity(&obstacle);
	const auto service = services(&engine)->shapeCast;
	const auto all = service->all(source, {10, 0, 0});
	ASSERT_TRUE(all.unresolved.empty());
	ASSERT_EQ(all.hits.size(), 1u);
	EXPECT_NEAR(all.hits.front().geometry.time, 0.3, 1e-9);
	const auto closest = service->cast(source, {10, 0, 0});
	ASSERT_TRUE(closest.unresolved.empty());
	ASSERT_EQ(closest.hits.size(), 1u);
	EXPECT_NEAR(closest.hits.front().geometry.time, 0.3, 1e-9);
	EXPECT_EQ(service->any(source, {10, 0, 0}), ShapeCastAnyResult::Hit);
}

TEST(MeshOnlyShapeCastTest, BoundsEntryIsNotAHitWithoutTriangleIntersection)
{
	Geometry::Mesh::Builder builder;
	const auto addFace = [&](float x, float y) {
		const auto a = builder.addVertex({x, y - 1, -1});
		const auto b = builder.addVertex({x, y + 1, -1});
		const auto c = builder.addVertex({x, y, 1});
		builder.addTriangle(a, b, c);
	};
	addFace(2, 4);
	addFace(6, 0);
	const auto target = std::move(builder).build();
	const auto source = triangle({0, -0.25f, -0.25f}, {0, 0.25f, -0.25f}, {0, 0, 0.25f});
	const auto identity = Matrix4x4::identity();
	const auto hit = ShapeCasting::cast(source, identity, target, identity, {10, 0, 0});
	ASSERT_EQ(hit.status, ShapeCasting::Status::Impact);
	EXPECT_NEAR(hit.time, 0.6, 1e-9);
	ASSERT_TRUE(hit.witness);
	EXPECT_NEAR((hit.witness->moving - hit.witness->obstacle).length(), 0, 1e-7);
	EXPECT_EQ(ShapeCasting::cast(source, identity, target, identity, {4, 0, 0}).status, ShapeCasting::Status::Miss);
}
