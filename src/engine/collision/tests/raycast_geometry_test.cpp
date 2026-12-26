#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "../../../../tests/common/collision/mesh_fixtures.hpp"
#include "core/geometry/camera_3d.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"

namespace
{
	// Brute force Moller-Trumbore reference: no BVH and no production
	// ray/triangle intersection. At shared vertices several face normals
	// are valid, so accept any nearest incident face.
	void checkFacetedRay(const spk::MeshCollider &collider, const spk::Matrix4x4 &matrix, const spk::Geometry::Ray &ray, double distance, const spk::Vector3 &normal)
	{
		using Point = spk::TVector3<double>;
		const auto vertices = collider.mesh().vertices();
		const auto indices = collider.mesh().indices();
		const auto world = [&](std::size_t index) {
			const auto &p = vertices[index];
			const auto transformed = matrix * spk::Vector4{p.x, p.y, p.z, 1};
			return Point{transformed.x, transformed.y, transformed.z};
		};
		const Point origin(ray.origin()), direction(ray.direction());
		constexpr double Tolerance = 1e-6;
		double nearest = std::numeric_limits<double>::infinity();
		std::vector<Point> normals;
		for (std::size_t i = 0; i < indices.size(); i += 3)
		{
			const auto a = world(indices[i]);
			const auto e1 = world(indices[i + 1]) - a;
			const auto e2 = world(indices[i + 2]) - a;
			const auto p = direction.cross(e2);
			const double determinant = e1.dot(p);
			if (determinant <= Tolerance)
			{
				continue;
			}
			const auto offset = origin - a;
			const double u = offset.dot(p) / determinant;
			const auto q = offset.cross(e1);
			const double v = direction.dot(q) / determinant;
			const double time = e2.dot(q) / determinant;
			if (u < -Tolerance || v < -Tolerance || u + v > 1 + Tolerance || time < 0 || time > ray.length())
			{
				continue;
			}
			if (time < nearest - Tolerance)
			{
				normals.clear();
			}
			if (time <= nearest + Tolerance)
			{
				nearest = (std::min)(nearest, time);
				auto n = e1.cross(e2);
				const double length = n.length();
				n = n / Point{length, length, length};
				normals.push_back(n);
			}
		}
		ASSERT_FALSE(normals.empty());
		EXPECT_NEAR(distance, nearest, Tolerance);
		EXPECT_NEAR(normal.length(), 1, Tolerance);
		bool matches = false;
		for (const auto &n : normals)
		{
			matches = matches || (n - Point(normal)).length() <= Tolerance;
		}
		EXPECT_TRUE(matches);
	}
}

TEST(RaycastGeometryTest, RayPointAndClosedDistanceRange)
{
	const spk::Geometry::Ray ray({1, 2, 3}, {0, 3, 4}, 5);
	EXPECT_EQ(ray.pointAt(0), spk::Vector3(1, 2, 3));
	EXPECT_EQ(ray.pointAt(5), spk::Vector3(1, 5, 7));
	spk::Simulation engine;
	spk::Entity3D body("box");
	auto &box = sparkle_test::collision::addMesh(body, sparkle_test::collision::Box{});
	body.transform().place({0, 0, -3});
	engine.addEntity(&body);
	const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({}, {0, 0, -2}, 2.5));
	ASSERT_TRUE(hit);
	EXPECT_EQ(hit->participant.collider, &box);
	EXPECT_EQ(hit->point, spk::Vector3(0, 0, -2.5f));
	EXPECT_EQ(hit->normal, spk::Vector3(0, 0, 1));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({}, {0, 0, -1}, 2.49)));
}

TEST(RaycastGeometryTest, SphereTangencyAndAffineNormal)
{
	spk::Simulation engine;
	spk::Entity3D body("ellipsoid");
	auto &sphere = sparkle_test::collision::addMesh(body, sparkle_test::collision::Sphere{});
	sphere.bind(sparkle_test::collision::Sphere{{}, 1});
	body.transform().rescale({2, 1, 0.5f});
	engine.addEntity(&body);
	const spk::Geometry::Ray centralRay({-5, 0, 0}, {1, 0, 0}, 10);
	const auto hit = spk::services(&engine)->raycast->cast(centralRay);
	ASSERT_TRUE(hit);
	EXPECT_NEAR(hit->distance, 3, 1e-6);
	checkFacetedRay(sphere, body.transform().modelMatrix(), centralRay, hit->distance, hit->normal);
	const spk::Geometry::Ray tangentRay({-5, 1, 0}, {1, 0, 0}, 10);
	const auto tangent = spk::services(&engine)->raycast->cast(tangentRay);
	ASSERT_TRUE(tangent);
	EXPECT_NEAR(tangent->distance, 5, 1e-6);
	checkFacetedRay(sphere, body.transform().modelMatrix(), tangentRay, tangent->distance, tangent->normal);
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({-5, 1.01f, 0}, {1, 0, 0}, 10)));
	const spk::Geometry::Ray obliqueRay({-5, 0.6f, 0}, {1, 0, 0}, 10);
	const auto oblique = spk::services(&engine)->raycast->cast(obliqueRay);
	ASSERT_TRUE(oblique);
	checkFacetedRay(sphere, body.transform().modelMatrix(), obliqueRay, oblique->distance, oblique->normal);
}

TEST(RaycastGeometryTest, AffineSharedEdgeDoesNotDisappear)
{
	spk::Simulation engine;
	spk::Entity3D body("shared edge");
	auto &collider = body.addComponent<spk::MeshCollider>();
	spk::Geometry::Mesh::Builder builder;
	const auto a = builder.addVertex({0, -1, 0});
	const auto b = builder.addVertex({0, 1, 0});
	const auto c = builder.addVertex({0.7f, 0, 1});
	const auto d = builder.addVertex({0.3f, 0, -1});
	builder.addTriangle(a, c, b);
	builder.addTriangle(a, b, d);
	collider.bind(std::move(builder).build());
	body.transform().rescale({2, 1, 0.5f});
	engine.addEntity(&body);
	const auto raycast = spk::services(&engine)->raycast;
	for (const float y : {-0.9f, -0.3f, 0.0f, 0.6f, 0.9f})
	{
		SCOPED_TRACE(y);
		const spk::Geometry::Ray ray({-5, y, 0}, {1, 0, 0}, 10);
		const auto hit = raycast->cast(ray);
		ASSERT_TRUE(hit);
		EXPECT_NEAR(hit->distance, 5, 1e-9);
		EXPECT_LT(hit->normal.x, 0);
		EXPECT_TRUE(raycast->any(ray));
		EXPECT_EQ(raycast->all(ray).size(), 1u);
		EXPECT_FALSE(raycast->any(spk::Geometry::Ray({5, y, 0}, {-1, 0, 0}, 10)));
	}
}

TEST(RaycastGeometryTest, CapsuleSideCapAndInterior)
{
	spk::Simulation engine;
	spk::Entity3D body("capsule");
	auto &capsule = sparkle_test::collision::addMesh(body, sparkle_test::collision::Capsule{});
	capsule.bind(sparkle_test::collision::Capsule{{}, 1, 2});
	engine.addEntity(&body);
	const spk::Geometry::Ray sideRay({-4, 0, 0}, {1, 0, 0}, 10);
	const spk::Geometry::Ray capRay({0, 5, 0}, {0, -1, 0}, 10);
	const spk::Geometry::Ray insideRay({}, {0, 1, 0}, 10);
	const auto side = spk::services(&engine)->raycast->cast(sideRay);
	const auto cap = spk::services(&engine)->raycast->cast(capRay);
	const auto inside = spk::services(&engine)->raycast->cast(insideRay);
	ASSERT_TRUE(side);
	ASSERT_TRUE(cap);
	EXPECT_FALSE(inside);
	EXPECT_NEAR(side->distance, 3, 1e-6);
	EXPECT_NEAR(cap->distance, 2, 1e-6);
	const auto matrix = body.transform().modelMatrix();
	checkFacetedRay(capsule, matrix, sideRay, side->distance, side->normal);
	checkFacetedRay(capsule, matrix, capRay, cap->distance, cap->normal);
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({-4, 2.9f, 0.9f}, {1, 0, 0}, 10)));
}

TEST(RaycastGeometryTest, RotatedBoxAndInteriorExit)
{
	spk::Simulation engine;
	spk::Entity3D body("box");
	auto &box = sparkle_test::collision::addMesh(body, sparkle_test::collision::Box{});
	box.bind(sparkle_test::collision::Box{{}, {4, 2, 1}});
	body.transform().setEulerRotation({0, 0, 90});
	engine.addEntity(&body);
	const auto hit = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({-5, 0, 0}, {1, 0, 0}, 10));
	const auto inside = spk::services(&engine)->raycast->cast(spk::Geometry::Ray({}, {0, 1, 0}, 10));
	ASSERT_TRUE(hit);
	EXPECT_FALSE(inside);
	EXPECT_NEAR(hit->distance, 4, 1e-5);
	EXPECT_NEAR(hit->normal.x, -1, 1e-5);
}

TEST(RaycastGeometryTest, MeshFrontFaceOnlyRejectsCoplanarAndDegenerate)
{
	spk::Simulation engine;
	spk::Entity3D body("mesh");
	auto &collider = body.addComponent<spk::MeshCollider>();
	spk::Geometry::Mesh::Builder builder;
	const auto a = builder.addVertex({0, 0, 0});
	const auto b = builder.addVertex({2, 0, 0});
	const auto c = builder.addVertex({0, 2, 0});
	builder.addTriangle(a, b, c);
	const auto d = builder.addVertex({4, 0, 0});
	const auto e = builder.addVertex({5, 0, 0});
	const auto f = builder.addVertex({6, 0, 0});
	builder.addTriangle(d, e, f);
	collider.bind(std::move(builder).build());
	engine.addEntity(&body);
	const auto raycast = spk::services(&engine)->raycast;
	const spk::Geometry::Ray front({0.25f, 0.25f, 1}, {0, 0, -1}, 2);
	const spk::Geometry::Ray back({0.25f, 0.25f, -1}, {0, 0, 1}, 2);
	const auto hit = raycast->cast(front);
	ASSERT_TRUE(hit);
	EXPECT_DOUBLE_EQ(hit->distance, 1);
	EXPECT_EQ(hit->normal, spk::Vector3(0, 0, 1));
	EXPECT_TRUE(raycast->any(front));
	EXPECT_EQ(raycast->all(front).size(), 1u);
	EXPECT_FALSE(raycast->cast(back));
	EXPECT_FALSE(raycast->any(back));
	EXPECT_TRUE(raycast->all(back).empty());
	EXPECT_FALSE(raycast->any(spk::Geometry::Ray({-1, 0.25f, 0}, {1, 0, 0}, 5)));
	EXPECT_FALSE(spk::services(&engine)->raycast->any(spk::Geometry::Ray({5, 0, 1}, {0, 0, -1}, 2)));
}

TEST(RaycastGeometryTest, ReflectedTransformReversesWorldWinding)
{
	spk::Simulation engine;
	spk::Entity3D body("reflected triangle");
	auto &collider = body.addComponent<spk::MeshCollider>();
	spk::Geometry::Mesh::Builder builder;
	const auto a = builder.addVertex({0, 0, 0});
	const auto b = builder.addVertex({2, 0, 0});
	const auto c = builder.addVertex({0, 2, 0});
	builder.addTriangle(a, b, c);
	collider.bind(std::move(builder).build());
	body.transform().rescale({-1, 1, 1});
	engine.addEntity(&body);
	const auto raycast = spk::services(&engine)->raycast;
	EXPECT_FALSE(raycast->any(spk::Geometry::Ray({-0.25f, 0.25f, 1}, {0, 0, -1}, 2)));
	const auto hit = raycast->cast(spk::Geometry::Ray({-0.25f, 0.25f, -1}, {0, 0, 1}, 2));
	ASSERT_TRUE(hit);
	EXPECT_DOUBLE_EQ(hit->distance, 1);
	EXPECT_EQ(hit->normal, spk::Vector3(0, 0, -1));
}

TEST(RaycastGeometryTest, CameraOffCenterAndWorldRotation)
{
	spk::Camera3D camera;
	camera.setPosition({3, 4, 5});
	camera.lookAt({8, 4, 5});
	camera.setPerspective(1.04719755f, 1, 0.1f, 30);
	const spk::Rect2D viewport{.anchor = {20, 40}, .size = {101, 101}};
	const auto center = camera.ray({70, 90}, viewport);
	const auto corner = camera.ray({20, 40}, viewport);
	ASSERT_TRUE(center);
	ASSERT_TRUE(corner);
	EXPECT_NEAR(center->direction().x, 1, 1e-6);
	EXPECT_NEAR(center->origin().x, 3.1, 1e-5);
	EXPECT_GT(corner->direction().y, 0);
	EXPECT_FALSE(camera.ray({121, 90}, viewport));
	camera.setOrthographic(-2, 2, -2, 2, 0.1f, 30);
	const auto left = camera.ray({20, 90}, viewport);
	const auto right = camera.ray({120, 90}, viewport);
	ASSERT_TRUE(left);
	ASSERT_TRUE(right);
	EXPECT_EQ(left->direction(), right->direction());
	EXPECT_GT((left->origin() - right->origin()).length(), 3.9);
}
