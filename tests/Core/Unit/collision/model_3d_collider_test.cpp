#include <gtest/gtest.h>

#include <type_traits>

#include "collision/mesh_collider.hpp"
#include "collision/model_3d_collider.hpp"
#include "engine/engine_headless.hpp"
#include "geometry/primitive_mesh.hpp"
#include "system/services.hpp"

namespace
{
	using namespace spk;

	Model3D::Blueprint character(float handRadius = 0.15f)
	{
		Model3D::Blueprint::Builder builder;
		auto &torso = builder.setRoot<Model3D::Blueprint::Element>("torso");
		torso.addCollisionGeometry(Geometry::Primitives::box({}, {1, 2, 1}));
		torso.addAttachmentPoint("shoulder", {0.5f, 0.75f, 0});
		auto &arm = torso.attach<Model3D::Blueprint::Element>("shoulder", "arm");
		arm.addCollisionGeometry(Geometry::Primitives::box({0, -0.5f, 0}, {0.2f, 1, 0.2f}));
		arm.addAttachmentPoint("wrist", {0, -1, 0});
		auto &hand = arm.attach<Model3D::Blueprint::Element>("wrist", "hand");
		hand.addCollisionGeometry(Geometry::Primitives::sphere({0, -handRadius, 0}, handRadius));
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
	// Binary-exact geometry and half-turns avoid making a tangency depend on
	// trigonometric rounding. Fully extended hands have centers at y = +/- 0.125.
	spk::Model3D::ObjectHeadless first(character(0.125f));
	spk::Model3D::ObjectHeadless second(character(0.125f));
	spk::Entity3D left("left");
	spk::Entity3D right("right");
	left.transform().place({0, -2, 0});
	right.transform().place({0, 2, 0});
	right.transform().setRotation(spk::Quaternion{1, 0, 0, 0});
	auto &a = left.addComponent<spk::Model3DCollider>();
	auto &b = right.addComponent<spk::Model3DCollider>();
	a.bind(&first);
	b.bind(&second);
	int entered = 0;
	int exited = 0;
	int contactEntries = 0;
	int contactExits = 0;
	int reciprocalEntries = 0;
	int reciprocalExits = 0;
	int penetrations = 0;
	int unrelated = 0;
	using Status = spk::Collision::Status;
	auto enter = a.element("hand").OnAABBIntersect().subscribe(Status::Entry, [&](const spk::AABBHit &hit) {
		EXPECT_EQ(hit.self.elementName, "hand");
		EXPECT_EQ(hit.other.elementName, "hand");
		EXPECT_EQ(hit.other.collider, &b);
		EXPECT_EQ(a.aabbContactCount(), 1u);
		EXPECT_EQ(b.aabbContactCount(), 1u);
		++entered;
	});
	auto exit = a.element("hand").OnAABBIntersect().subscribe(Status::Exit, [&](const spk::AABBHit &) {
		++exited;
	});
	auto contact = a.element("hand").OnContact().subscribe(Status::Entry, [&](const spk::CollisionHit &hit) {
		EXPECT_EQ(hit.self.elementName, "hand");
		EXPECT_EQ(hit.other.elementName, "hand");
		EXPECT_EQ(hit.other.collider, &b);
		EXPECT_TRUE(hit.surfaceOnly);
		EXPECT_FALSE(hit.penetrationDepth);
		++contactEntries;
	});
	auto contactExit = a.element("hand").OnContact().subscribe(Status::Exit, [&](const spk::CollisionHit &) {
		++contactExits;
	});
	auto reciprocal = b.element("hand").OnContact().subscribe(Status::Entry, [&](const spk::CollisionHit &hit) {
		EXPECT_EQ(hit.other.collider, &a);
		EXPECT_TRUE(hit.surfaceOnly);
		EXPECT_FALSE(hit.penetrationDepth);
		++reciprocalEntries;
	});
	auto reciprocalExit = b.element("hand").OnContact().subscribe(Status::Exit, [&](const spk::CollisionHit &) {
		++reciprocalExits;
	});
	auto penetrationA = a.element("hand").OnPenetration().subscribe(Status::Entry, [&](const spk::CollisionHit &) {
		++penetrations;
	});
	auto penetrationB = b.element("hand").OnPenetration().subscribe(Status::Entry, [&](const spk::CollisionHit &) {
		++penetrations;
	});
	auto torso = a.element("torso").OnAABBIntersect().subscribe(Status::Entry, [&](const spk::AABBHit &) {
		++unrelated;
	});
	spk::EngineHeadless engine;
	engine.addEntity(&left);
	engine.addEntity(&right);
	first.attachment("torso", "shoulder").setRotation(spk::Quaternion{0, 0, 1, 0});
	EXPECT_EQ(entered, 0);
	second.attachment("torso", "shoulder").setRotation(spk::Quaternion{0, 0, 1, 0});
	EXPECT_EQ(entered, 1);
	EXPECT_EQ(contactEntries, 1);
	EXPECT_EQ(reciprocalEntries, 1);
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);
	EXPECT_EQ(a.penetrationCount(), 0u);
	EXPECT_EQ(b.penetrationCount(), 0u);
	EXPECT_EQ(unrelated, 0);
	b.deactivate();
	EXPECT_EQ(exited, 1);
	EXPECT_EQ(contactExits, 1);
	EXPECT_EQ(reciprocalExits, 1);
	b.activate();
	EXPECT_EQ(entered, 2);
	EXPECT_EQ(contactEntries, 2);
	EXPECT_EQ(reciprocalEntries, 2);
	second.attachment("torso", "shoulder").setRotation(spk::Quaternion::identity());
	EXPECT_EQ(exited, 2);
	EXPECT_EQ(contactExits, 2);
	EXPECT_EQ(reciprocalExits, 2);
	EXPECT_EQ(a.aabbContactCount(), 0u);
	EXPECT_EQ(b.aabbContactCount(), 0u);
	EXPECT_EQ(penetrations, 0);
}

TEST(Model3DColliderTest, MultipleGroupsAndAutomaticCompositeBinding)
{
	static_assert(std::is_base_of_v<spk::CompositeCollider, spk::Model3DCollider>);
	spk::Model3D::Blueprint::Builder builder;
	auto &root = builder.setRoot<spk::Model3D::Blueprint::Element>("root");
	root.addAttachmentPoint("joint", {0, 0, -2});
	auto &child = root.attach<spk::Model3D::Blueprint::Element>("joint", "child");
	child.addCollisionGeometry(spk::Geometry::Primitives::cube({}, 1));
	child.addCollisionGeometry(spk::Geometry::Primitives::cube({0, 0, -2}, 1));
	spk::Model3D::ObjectHeadless model(builder.build());
	spk::EngineHeadless engine;
	spk::Entity3D entity("character");
	auto &body = entity.addComponent<spk::MeshCollider>();
	body.bind(spk::Geometry::Primitives::cube({}, 1));
	const auto movement = spk::Collider::GroupMask{}.set(0);
	const auto interaction = spk::Collider::GroupMask{}.set(1);
	body.setGroupMask(movement);
	auto &detail = entity.addComponent<spk::Model3DCollider>();
	detail.setGroupMask(interaction);
	detail.bind(&model);
	engine.addEntity(&entity);
	EXPECT_EQ(detail.meshCount(), 2u);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 2u);
	const spk::Geometry::Ray ray({0, 0, 2}, {0, 0, -1}, 10);
	const auto raycast = spk::services(&engine)->raycast;
	const auto hits = raycast->all(ray, {.groups = interaction});
	ASSERT_EQ(hits.size(), 2u);
	EXPECT_EQ(hits[0].participant.elementName, "child");
	EXPECT_EQ(hits[0].participant.elementId, model.element("child").collisionIdentity());
	EXPECT_EQ(hits[0].participant.geometryIndex, 0u);
	EXPECT_EQ(hits[1].participant.geometryIndex, 1u);
	const auto coarse = raycast->all(ray, {.groups = movement});
	ASSERT_EQ(coarse.size(), 1u);
	EXPECT_EQ(coarse.front().participant.collider, &body);
	model.attachment("root", "joint").setRotation(spk::Vector3{0, 90, 0});
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 2u);
	EXPECT_EQ(detail.meshCount(), 2u);
	detail.bind(nullptr);
	EXPECT_EQ(detail.meshCount(), 0u);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
}

TEST(Model3DColliderTest, ModelDestructionRemovesGeometryAndAllowsRebinding)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("character");
	auto &collider = entity.addComponent<spk::Model3DCollider>();
	engine.addEntity(&entity);
	{
		spk::Model3D::ObjectHeadless model(character());
		collider.bind(&model);
		ASSERT_EQ(spk::services(&engine)->colliders->count(), 1u);
	}
	EXPECT_EQ(collider.model(), nullptr);
	EXPECT_FALSE(collider.hasGeometry());
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
	spk::Model3D::ObjectHeadless replacement(character());
	collider.bind(&replacement);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	collider.unbind();
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
}
