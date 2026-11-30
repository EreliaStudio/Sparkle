#include <gtest/gtest.h>

#include <future>
#include <utility>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/collision_system.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"

namespace
{
	using Status = spk::CollisionSystem::Status;
	using Ray = spk::Geometry::Ray;
}

TEST(CollisionSystemTest, ClosestAndAllHitsUseWorldDistanceAndStableKeys)
{
	spk::EngineHeadless engine;
	spk::Entity3D near("Near");
	spk::Entity3D far("Far");
	engine.addEntity(&near);
	engine.addEntity(&far);
	near.transform().place({0, 0, 3});
	far.transform().place({0, 0, 6});
	auto &first = near.addComponent<spk::SphereCollider>();
	first.setRadius(1);
	auto &second = far.addComponent<spk::BoxCollider>();
	second.setHalfExtents({1, 1, 1});

	auto &system = engine.addSystem<spk::CollisionSystem>();
	const auto view = system.capture();
	const Ray ray({}, {0, 0, 1}, 10);
	const auto closest = view.raycast(ray);
	ASSERT_EQ(closest.status, Status::Complete);
	ASSERT_TRUE(closest.hit);
	EXPECT_NEAR(closest.hit->intersection.distance, 2.0, 1e-12);
	EXPECT_EQ(system.resolve(closest.hit->collider), &first);
	const auto all = view.raycastAll(ray);
	ASSERT_EQ(all.hitContainer.size(), 2u);
	EXPECT_EQ(system.resolve(all.hitContainer[1].collider), &second);
	EXPECT_EQ(all.hitContainer[1].intersection.distance, 5.0);
}

TEST(CollisionSystemTest, RetainedViewSurvivesRemovalAndNewRegistration)
{
	spk::EngineHeadless engine;
	spk::Entity3D actor("Actor");
	engine.addEntity(&actor);
	auto &first = actor.addComponent<spk::SphereCollider>();
	auto &system = engine.addSystem<spk::CollisionSystem>();
	const Ray ray({-3, 0, 0}, {1, 0, 0}, 6);
	const auto old = system.capture();
	const auto oldHit = old.raycast(ray);
	ASSERT_TRUE(oldHit.hit);
	const auto oldKey = oldHit.hit->collider;

	actor.removeComponent(first);
	EXPECT_EQ(system.resolve(oldKey), nullptr);
	auto &replacement = actor.addComponent<spk::SphereCollider>();
	replacement.setRadius(1);
	const auto current = system.capture().raycast(ray);
	ASSERT_TRUE(current.hit);
	EXPECT_NE(current.hit->collider, oldKey);
	EXPECT_EQ(system.resolve(current.hit->collider), &replacement);
	auto reader = std::async(std::launch::async, [old, ray] {
		return old.raycast(ray);
	});
	const auto retained = reader.get();
	ASSERT_TRUE(retained.hit);
	EXPECT_EQ(retained.hit->collider, oldKey);
	EXPECT_NEAR(retained.hit->intersection.distance, 2.5, 1e-12);
}

TEST(CollisionSystemTest, ParentTransformAndActivationAreCaptured)
{
	spk::EngineHeadless engine;
	spk::Entity3D parent("Parent");
	spk::Entity3D child("Child", &parent);
	engine.addEntity(&parent);
	parent.transform().place({0, 0, 4});
	parent.transform().rescale({2, 2, 2});
	child.transform().place({0, 0, 1});
	auto &collider = child.addComponent<spk::SphereCollider>();
	collider.setRadius(1);
	auto &system = engine.addSystem<spk::CollisionSystem>();
	const Ray ray({}, {0, 0, 1}, 20);
	const auto hit = system.capture().raycast(ray);
	ASSERT_TRUE(hit.hit);
	EXPECT_NEAR(hit.hit->intersection.distance, 4.0, 1e-6);
	parent.deactivate();
	EXPECT_FALSE(system.capture().raycast(ray).hit);
	parent.activate();
	parent.transform().rescale({1, 2, 1});
	EXPECT_EQ(system.capture().raycast(ray).status, Status::Indeterminate);
}

TEST(CollisionSystemTest, FiltersSelectColliderCategoriesAndModes)
{
	spk::EngineHeadless engine;
	spk::Entity3D actor("Actor");
	engine.addEntity(&actor);
	auto &sensor = actor.addComponent<spk::SphereCollider>();
	sensor.setMode(spk::Collider::Mode::Trigger);
	sensor.setCategory(2);
	auto &body = actor.addComponent<spk::CapsuleCollider>();
	body.setCategory(4);
	auto &system = engine.addSystem<spk::CollisionSystem>();
	const Ray ray({-3, 0, 0}, {1, 0, 0}, 6);
	const auto view = system.capture();
	EXPECT_EQ(view.raycast(ray).status, Status::Complete);
	spk::CollisionSystem::Filter filter;
	filter.categories = 2;
	const auto hit = view.raycast(ray, filter);
	ASSERT_EQ(hit.status, Status::Complete);
	ASSERT_TRUE(hit.hit);
	filter.triggers = false;
	EXPECT_FALSE(view.raycast(ray, filter).hit);
}

TEST(CollisionSystemTest, StaticTriangleMeshRayReturnsFeatureAndPinsGeometry)
{
	spk::EngineHeadless engine;
	spk::Entity3D wall("Wall");
	engine.addEntity(&wall);
	auto &collider = wall.addComponent<spk::MeshCollider>();
	spk::TriangleMesh::Builder builder;
	(void)builder.addVertex({0, 0, 0});
	(void)builder.addVertex({2, 0, 0});
	(void)builder.addVertex({0, 2, 0});
	builder.addTriangle(0, 1, 2);
	collider.bind(std::move(builder).build());
	auto &system = engine.addSystem<spk::CollisionSystem>();
	const auto old = system.capture();
	collider.unbind();
	const Ray ray({0.5, 0.5, 2}, {0, 0, -1}, 4);
	EXPECT_FALSE(system.capture().raycast(ray).hit);
	const auto hit = old.raycast(ray);
	ASSERT_EQ(hit.status, Status::Complete);
	ASSERT_TRUE(hit.hit);
	ASSERT_TRUE(hit.hit->triangle);
	EXPECT_EQ(*hit.hit->triangle, 0u);
	EXPECT_EQ(hit.hit->intersection.distance, 2.0);
}

TEST(CollisionSystemTest, PairAndRegionQueriesApplyMasksAndOwnerFiltering)
{
	spk::EngineHeadless engine;
	spk::Entity3D first("First");
	spk::Entity3D second("Second");
	engine.addEntity(&first);
	engine.addEntity(&second);
	second.transform().place({1.5f, 0, 0});
	auto &a = first.addComponent<spk::SphereCollider>();
	a.setRadius(1);
	auto &sensor = first.addComponent<spk::SphereCollider>();
	sensor.setRadius(2);
	auto &b = second.addComponent<spk::BoxCollider>();
	b.setHalfExtents({1, 1, 1});
	auto &system = engine.addSystem<spk::CollisionSystem>();
	const auto view = system.capture();
	const auto aKey = system.key(a);
	const auto sensorKey = system.key(sensor);
	const auto bKey = system.key(b);
	ASSERT_TRUE(aKey);
	ASSERT_TRUE(sensorKey);
	ASSERT_TRUE(bKey);
	using ContactStatus = spk::Geometry::Contact::Status;
	const auto contact = view.overlap(*aKey, *bKey);
	ASSERT_EQ(contact.status, ContactStatus::Penetrating);
	EXPECT_NEAR(contact.penetration, 0.5, 1e-12);
	EXPECT_EQ(view.overlap(*bKey, *aKey).normal, -contact.normal);
	EXPECT_EQ(view.overlap(*aKey, *sensorKey).status, ContactStatus::Filtered);
	const auto hits = view.overlap(spk::Geometry::Sphere{{0, 0, 0}, 1});
	EXPECT_EQ(hits.status, Status::Complete);
	EXPECT_EQ(hits.hitContainer.size(), 3u);
	b.setMask(0);
	EXPECT_EQ(system.capture().overlap(*aKey, *bKey).status, ContactStatus::Filtered);
	EXPECT_EQ(view.overlap(*aKey, *bKey).status, ContactStatus::Penetrating);
}

TEST(CollisionSystemTest, AnyHitAndOldViewsRemainIndependentOfEngineLifetime)
{
	spk::CollisionSystem::View retained;
	{
		spk::EngineHeadless engine;
		spk::Entity3D actor("Actor");
		engine.addEntity(&actor);
		(void)actor.addComponent<spk::CapsuleCollider>();
		auto &collision = engine.addSystem<spk::CollisionSystem>();
		retained = collision.capture();
	}
	const auto hit = retained.raycastAny(Ray({-3, 0, 0}, {1, 0, 0}, 6));
	EXPECT_EQ(hit.status, Status::Complete);
	ASSERT_TRUE(hit.hit);
	EXPECT_NEAR(hit.hit->intersection.distance, 2.7, 1e-12);
}

TEST(CollisionSystemTest, SharedMeshIndexIsCookedOnceAndRetainedAcrossCaptures)
{
	spk::EngineHeadless engine;
	spk::Entity3D first("First");
	spk::Entity3D second("Second");
	engine.addEntity(&first);
	engine.addEntity(&second);
	spk::TriangleMesh::Builder builder;
	(void)builder.addVertex({0, 0, 0});
	(void)builder.addVertex({2, 0, 0});
	(void)builder.addVertex({0, 2, 0});
	builder.addTriangle(0, 1, 2);
	const auto mesh = std::move(builder).build();
	auto &a = first.addComponent<spk::MeshCollider>();
	auto &b = second.addComponent<spk::MeshCollider>();
	a.bind(mesh);
	b.bind(mesh);
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto old = collision.capture();
	EXPECT_EQ(old.meshCookCount(), 1u);
	second.transform().place({0, 0, 2});
	EXPECT_EQ(collision.capture().meshCookCount(), 0u);
	a.unbind();
	b.unbind();
	EXPECT_EQ(collision.capture().size(), 0u);
	EXPECT_TRUE(old.raycast(Ray({0.25, 0.25, 1}, {0, 0, -1}, 2)).hit);
}

TEST(CollisionSystemTest, MeshOverlapReportsSurfaceFeatureAndSymmetricContact)
{
	spk::EngineHeadless engine;
	spk::Entity3D wall("Wall");
	spk::Entity3D actor("Actor");
	engine.addEntity(&wall);
	engine.addEntity(&actor);
	wall.transform().rescale({2, 2, 2});
	actor.transform().place({0.5f, 0.5f, 0.25f});
	spk::TriangleMesh::Builder builder;
	(void)builder.addVertex({0, 0, 0});
	(void)builder.addVertex({2, 0, 0});
	(void)builder.addVertex({0, 2, 0});
	builder.addTriangle(0, 1, 2);
	auto &mesh = wall.addComponent<spk::MeshCollider>();
	mesh.bind(std::move(builder).build());
	auto &sphere = actor.addComponent<spk::SphereCollider>();
	sphere.setRadius(0.5);
	auto &system = engine.addSystem<spk::CollisionSystem>();
	const auto view = system.capture();
	const auto meshKey = system.key(mesh);
	const auto sphereKey = system.key(sphere);
	ASSERT_TRUE(meshKey);
	ASSERT_TRUE(sphereKey);
	const auto contact = view.overlap(*sphereKey, *meshKey);
	ASSERT_EQ(contact.status, spk::Geometry::Contact::Status::Penetrating);
	EXPECT_TRUE(contact.complete);
	EXPECT_EQ(contact.secondFeature, std::optional<std::size_t>{0});
	EXPECT_NEAR(contact.penetration, 0.25, 1e-12);
	EXPECT_EQ(contact.normal, (spk::Geometry::Vector{0, 0, 1}));
	const auto reverse = view.overlap(*meshKey, *sphereKey);
	EXPECT_EQ(reverse.normal, -contact.normal);
	EXPECT_EQ(reverse.firstFeature, contact.secondFeature);
	const auto region = view.overlap(spk::Geometry::Sphere{{0.5, 0.5, 0.25}, 0.5});
	EXPECT_EQ(region.status, Status::Complete);
	EXPECT_EQ(region.hitContainer.size(), 2u);
}
