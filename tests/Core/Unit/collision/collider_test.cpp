#include <gtest/gtest.h>

#include <limits>
#include <utility>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"

TEST(ColliderTest, MultipleDerivedBehavioursUseEngineScopedRegistry)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D entity("Actor");
	first.addEntity(&entity);
	auto &sphere = entity.addBehaviour<spk::SphereCollider>();
	auto &capsule = entity.addBehaviour<spk::CapsuleCollider>();
	auto &registry = spk::Registry<spk::Collider, spk::EngineHeadless *>::instance();
	EXPECT_EQ(registry.elements(&first).size(), 2u);
	EXPECT_TRUE(registry.elements(&first).contains(&sphere));
	EXPECT_TRUE(registry.elements(&first).contains(&capsule));
	EXPECT_TRUE(registry.elements(&second).empty());
	entity.removeBehaviour(sphere);
	EXPECT_EQ(registry.elements(&first).size(), 1u);
	first.removeEntity(&entity);
	second.addEntity(&entity);
	EXPECT_TRUE(registry.elements(&first).empty());
	EXPECT_TRUE(registry.elements(&second).contains(&capsule));
}

TEST(ColliderTest, InvalidDimensionsDoNotReplacePreviousGeometry)
{
	spk::SphereCollider sphere;
	sphere.setRadius(2);
	const auto revision = sphere.revision();
	EXPECT_THROW(sphere.setRadius(-1), spk::Exception);
	EXPECT_THROW(sphere.setRadius(std::numeric_limits<double>::infinity()), spk::Exception);
	EXPECT_EQ(sphere.radius(), 2);
	EXPECT_EQ(sphere.revision(), revision);

	spk::CapsuleCollider capsule;
	capsule.setDimensions(0.5, 1.0);
	EXPECT_THROW(capsule.setDimensions(2, 1), spk::Exception);
	EXPECT_EQ(capsule.radius(), 0.5);
	EXPECT_EQ(capsule.height(), 1);

	spk::BoxCollider box;
	EXPECT_THROW(box.setHalfExtents({1, 0, 1}), spk::Exception);
	EXPECT_EQ(box.halfExtents(), (spk::Geometry::Vector{0.5, 0.5, 0.5}));
}

TEST(ColliderTest, MeshBindingIsShallowAndTransactional)
{
	spk::TriangleMesh::Builder builder;
	(void)builder.addVertex({0, 0, 0});
	(void)builder.addVertex({1, 0, 0});
	(void)builder.addVertex({0, 1, 0});
	builder.addTriangle(0, 1, 2);
	const auto mesh = std::move(builder).build();
	spk::MeshCollider collider;
	collider.bind(mesh);
	EXPECT_EQ(collider.mesh().identifier(), mesh.identifier());
	EXPECT_EQ(collider.mesh().vertices().data(), mesh.vertices().data());

	spk::TriangleMesh::Builder invalid;
	(void)invalid.addVertex({0, 0, 0});
	invalid.addIndex(0);
	const auto malformed = std::move(invalid).build();
	EXPECT_THROW(collider.bind(malformed), spk::Exception);
	EXPECT_EQ(collider.mesh().identifier(), mesh.identifier());
	collider.unbind();
	EXPECT_TRUE(collider.mesh().empty());
}

TEST(ColliderTest, InheritedActivationAndEditionNotification)
{
	spk::Entity3D parent("Parent");
	spk::Entity3D child("Child", &parent);
	auto &collider = child.addBehaviour<spk::SphereCollider>();
	unsigned edits = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++edits;
	});
	collider.setMode(spk::Collider::Mode::Trigger);
	collider.setCenter({0, 1, 0});
	collider.setCategory(2);
	collider.setMask(4);
	EXPECT_EQ(edits, 4u);
	EXPECT_TRUE(collider.isEffectivelyActive());
	parent.deactivate();
	EXPECT_FALSE(collider.isEffectivelyActive());
	parent.activate();
	collider.deactivate();
	EXPECT_FALSE(collider.isEffectivelyActive());
}

TEST(ColliderTest, TransformEditionSubscriptionFollowsAttachment)
{
	spk::Entity3D first("First");
	spk::Entity3D second("Second");
	spk::SphereCollider collider;
	unsigned editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	first.transform().move({1, 0, 0});
	EXPECT_EQ(editions, 0u);
	collider.attach(&first);
	editions = 0;
	first.transform().move({1, 0, 0});
	EXPECT_EQ(editions, 1u);
	collider.attach(&second);
	editions = 0;
	first.transform().move({1, 0, 0});
	EXPECT_EQ(editions, 0u);
	second.transform().move({1, 0, 0});
	EXPECT_EQ(editions, 1u);
	collider.attach(nullptr);
	editions = 0;
	second.transform().move({1, 0, 0});
	EXPECT_EQ(editions, 0u);
}

TEST(ColliderTest, AncestorMovementNotifiesColliderWithoutUpdate)
{
	spk::Entity3D parent("Parent");
	spk::Entity3D child("Child", &parent);
	auto &collider = child.addBehaviour<spk::SphereCollider>();
	const auto revision = collider.revision();
	parent.transform().move({3, 0, 0});
	EXPECT_EQ(collider.revision(), revision + 1);
	EXPECT_EQ(child.transform().position(spk::ReferenceFrame::World), spk::Vector3(3, 0, 0));
}
