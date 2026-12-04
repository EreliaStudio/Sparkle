#include <gtest/gtest.h>

#include "collision/model_3d_collider.hpp"
#include "engine/engine_headless.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;

	Model3D::Blueprint character()
	{
		Model3D::Blueprint::Builder builder;
		auto &torso = builder.setRoot<Model3D::Blueprint::Element>("torso");
		torso.addCollisionGeometry(CollisionGeometry::Box{{}, {1, 2, 1}});
		torso.addAttachmentPoint("shoulder", {0.5f, 0.75f, 0});
		auto &arm = torso.attach<Model3D::Blueprint::Element>("shoulder", "arm");
		arm.addCollisionGeometry(CollisionGeometry::Box{{0, -0.5f, 0}, {0.2f, 1, 0.2f}});
		arm.addAttachmentPoint("wrist", {0, -1, 0});
		auto &hand = arm.attach<Model3D::Blueprint::Element>("wrist", "hand");
		hand.addCollisionGeometry(CollisionGeometry::Sphere{{0, -0.15f, 0}, 0.15f});
		return builder.build();
	}

	bool contains(const EngineHeadless &engine, const Collider &collider, const Geometry::AxisAlignedBox &box)
	{
		bool found = false;
		EXPECT_TRUE(spk::services(&engine)->colliders->query(box, [&](const Collider &candidate) {
			found |= &candidate == &collider;
			return true;
		}));
		return found;
	}
}

TEST(Model3DColliderTest, ArticulationUpdatesRegisteredBounds)
{
	spk::Model3D::ObjectHeadless model(character());
	spk::EngineHeadless engine;
	spk::Entity3D entity("character");
	auto &collider = entity.addComponent<spk::Model3DCollider>();
	engine.addEntity(&entity);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
	collider.bind(&model);
	ASSERT_EQ(spk::services(&engine)->colliders->count(), 1u);
	const spk::Geometry::AxisAlignedBox wall{{1.65f, 0.6f, -0.2f}, {1.8f, 0.9f, 0.2f}};
	EXPECT_FALSE(contains(engine, collider, wall));
	model.attachment("torso", "shoulder").setRotation(spk::Vector3{0, 0, 90});
	EXPECT_TRUE(contains(engine, collider, wall));
	const auto &hand = model.element("hand");
	EXPECT_TRUE(collider.geometryBoundingBox(hand, hand.definition().collisionGeometries().front()).overlaps(wall));
	entity.transform().move({0, 5, 0});
	EXPECT_FALSE(contains(engine, collider, wall));
	collider.bind(nullptr);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
}

TEST(Model3DColliderTest, IndependentPosesAndStationaryFirstModel)
{
	spk::Model3D::ObjectHeadless first(character());
	spk::Model3D::ObjectHeadless second(character());
	spk::Entity3D left("left");
	spk::Entity3D right("right");
	left.transform().place({-1.75f, 0, 0});
	right.transform().place({1.75f, 0, 0});
	right.transform().setEulerRotation({0, 180, 0});
	auto &a = left.addComponent<spk::Model3DCollider>();
	auto &b = right.addComponent<spk::Model3DCollider>();
	a.bind(&first);
	b.bind(&second);
	spk::EngineHeadless engine;
	engine.addEntity(&left);
	engine.addEntity(&right);
	first.attachment("torso", "shoulder").setRotation(spk::Vector3{0, 0, 90});
	EXPECT_FALSE(contains(engine, b, a.boundingBox()));
	int editions = 0;
	auto contract = a.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	second.attachment("torso", "shoulder").setRotation(spk::Vector3{0, 0, 90});
	EXPECT_TRUE(contains(engine, b, a.boundingBox()));
	EXPECT_TRUE(contains(engine, a, b.boundingBox()));
	EXPECT_EQ(editions, 0);
	const auto &leftHand = first.element("hand");
	const auto &rightHand = second.element("hand");
	EXPECT_TRUE(a.geometryBoundingBox(leftHand, leftHand.definition().collisionGeometries().front()).overlaps(b.geometryBoundingBox(rightHand, rightHand.definition().collisionGeometries().front())));
	second.attachment("torso", "shoulder").setRotation(spk::Vector3{});
	EXPECT_FALSE(contains(engine, b, a.boundingBox()));
	EXPECT_EQ(editions, 0);
}

TEST(Model3DColliderTest, StationaryHandReceivesReciprocalContactEvents)
{
	spk::Model3D::ObjectHeadless first(character());
	spk::Model3D::ObjectHeadless second(character());
	spk::Entity3D left("left");
	spk::Entity3D right("right");
	left.transform().place({-1.75f, 0, 0});
	right.transform().place({1.75f, 0, 0});
	right.transform().setEulerRotation({0, 180, 0});
	auto &a = left.addComponent<spk::Model3DCollider>();
	auto &b = right.addComponent<spk::Model3DCollider>();
	a.bind(&first);
	b.bind(&second);
	int entered = 0;
	int exited = 0;
	int exact = 0;
	int unrelated = 0;
	auto enter = a.element("hand").OnAABBIntersect().subscribe(spk::Collision::Status::Entry, [&](const spk::AABBHit &hit) {
		EXPECT_EQ(hit.self.elementName, "hand");
		EXPECT_EQ(hit.other.elementName, "hand");
		EXPECT_EQ(hit.other.collider, &b);
		EXPECT_EQ(a.aabbContactCount(), 1u);
		EXPECT_EQ(b.aabbContactCount(), 1u);
		++entered;
	});
	auto exit = a.element("hand").OnAABBIntersect().subscribe(spk::Collision::Status::Exit, [&](const spk::AABBHit &) {
		++exited;
	});
	auto collision = a.element("hand").OnContact().subscribe(spk::Collision::Status::Entry, [&](const spk::CollisionHit &) {
		++exact;
	});
	auto torso = a.element("torso").OnAABBIntersect().subscribe(spk::Collision::Status::Entry, [&](const spk::AABBHit &) {
		++unrelated;
	});
	spk::EngineHeadless engine;
	engine.addEntity(&left);
	engine.addEntity(&right);
	first.attachment("torso", "shoulder").setRotation(spk::Vector3{0, 0, 90});
	EXPECT_EQ(entered, 0);
	second.attachment("torso", "shoulder").setRotation(spk::Vector3{0, 0, 90});
	EXPECT_EQ(entered, 1);
	EXPECT_EQ(exact, 1);
	EXPECT_EQ(unrelated, 0);
	b.deactivate();
	EXPECT_EQ(exited, 1);
	b.activate();
	EXPECT_EQ(entered, 2);
	second.attachment("torso", "shoulder").setRotation(spk::Vector3{});
	EXPECT_EQ(exited, 2);
	EXPECT_EQ(a.aabbContactCount(), 0u);
}
