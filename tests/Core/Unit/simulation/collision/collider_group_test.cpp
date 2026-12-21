#include <gtest/gtest.h>

#include <set>

#include "simulation/collision/mesh_collider.hpp"
#include "simulation/collision/spatial_query_services.hpp"
#include "simulation/services.hpp"
#include "simulation/simulation.hpp"

namespace
{
	spk::Geometry::Mesh triangle()
	{
		spk::Geometry::Mesh::Builder builder;
		const auto a = builder.addVertex({0, 0, 0});
		const auto b = builder.addVertex({1, 0, 0});
		const auto c = builder.addVertex({0, 1, 0});
		builder.addTriangle(a, b, c);
		return std::move(builder).build();
	}
}

TEST(ColliderGroupTest, SameEntityCanHaveIndependentGroups)
{
	spk::Simulation engine;
	spk::Entity3D entity("entity");
	entity.addLayer("group-test-layer");
	entity.addTag("group-test-tag");
	auto &first = entity.addComponent<spk::MeshCollider>();
	auto &second = entity.addComponent<spk::MeshCollider>();
	first.bind(triangle());
	second.bind(triangle());
	const auto a = spk::Collider::GroupMask{}.set(127);
	const auto b = spk::Collider::GroupMask{}.set(64);
	first.setGroupMask(a);
	second.setGroupMask(b);
	engine.addEntity(&entity);
	const auto service = spk::services(&engine)->colliders;
	const auto query = [&](const spk::Geometry::BVH::Filter &filter) {
		std::set<const spk::Collider *> result;
		EXPECT_TRUE(service->query({{-1, -1, -1}, {2, 2, 2}}, filter, [&](const spk::Collider &collider) {
			EXPECT_TRUE(result.insert(&collider).second);
			return true;
		}));
		return result;
	};
	EXPECT_EQ(query({}), (std::set<const spk::Collider *>{&first, &second}));
	EXPECT_EQ(query({.groups = a}), (std::set<const spk::Collider *>{&first}));
	EXPECT_EQ(query({.layers = entity.layerMask(), .tags = entity.tagMask(), .groups = b}), (std::set<const spk::Collider *>{&second}));
	EXPECT_TRUE(query({.groups = spk::Collider::GroupMask{}}).empty());
	const auto bounds = first.boundingBox();
	int notifications = 0;
	auto contract = first.subscribeToEdition([&](const spk::Collider &) {
		++notifications;
		EXPECT_TRUE(query({.groups = a}).empty());
		EXPECT_EQ(query({.groups = b}).size(), 2u);
	});
	first.setGroupMask(b);
	first.setGroupMask(b);
	EXPECT_EQ(notifications, 1);
	EXPECT_EQ(first.boundingBox(), bounds);
	entity.removeComponent(second);
	EXPECT_EQ(query({.groups = b}), (std::set<const spk::Collider *>{&first}));
}

TEST(ColliderGroupTest, CombinedDimensionsMustMatchOneLeafAndRayUsesGroup)
{
	spk::Simulation engine;
	spk::Entity3D first("first"), second("second");
	first.addLayer("group-test-ray-layer");
	second.addTag("group-test-ray-tag");
	auto &a = first.addComponent<spk::MeshCollider>();
	auto &b = second.addComponent<spk::MeshCollider>();
	a.bind(triangle());
	b.bind(triangle());
	second.transform().place({0, 0, -2});
	const auto group = spk::Collider::GroupMask{}.set(127);
	b.setGroupMask(group);
	engine.addEntity(&first);
	engine.addEntity(&second);
	const auto service = spk::services(&engine)->raycast;
	const spk::Geometry::Ray ray({0.25f, 0.25f, 2}, {0, 0, -1}, 10);
	EXPECT_FALSE(service->any(ray, {.layers = first.layerMask(), .tags = second.tagMask(), .groups = group}));
	const auto hit = service->cast(ray, {.groups = group});
	ASSERT_TRUE(hit);
	EXPECT_EQ(hit->participant.collider, &b);
	EXPECT_DOUBLE_EQ(hit->distance, 4);
	b.setGroupMask({});
	EXPECT_FALSE(service->any(ray, {.groups = group}));
}

TEST(ColliderGroupTest, NamedMembershipAndFilterAreIndependent)
{
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<spk::MeshCollider>();
	EXPECT_TRUE(collider.groupMask().none());
	collider.setGroups({"named-group-a", "named-group-b"});
	EXPECT_TRUE(collider.hasGroup("named-group-a"));
	EXPECT_TRUE(collider.hasGroup("named-group-b"));
	collider.addGroup("named-group-c");
	collider.removeGroup("named-group-a");
	collider.removeGroup("unknown-group");
	EXPECT_FALSE(collider.hasGroup("named-group-a"));
	EXPECT_TRUE(collider.hasGroup("named-group-b"));
	EXPECT_TRUE(collider.hasGroup("named-group-c"));
	const spk::Collider::Filter filter{.groups = spk::NamedMaskRegistry::groups().mask("named-group-b")};
	collider.setContactFilter(filter);
	EXPECT_EQ(collider.contactFilter().groups, filter.groups);
	EXPECT_TRUE(collider.hasGroup("named-group-c"));
	collider.setGroups({});
	EXPECT_TRUE(collider.groupMask().none());
	EXPECT_EQ(collider.contactFilter().groups, filter.groups);
}
