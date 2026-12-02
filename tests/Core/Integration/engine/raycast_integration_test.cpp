#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <vector>

#include "collision/box_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"

TEST(RaycastIntegrationTest, FiltersTrackLiveCategoriesAndLifecycle)
{
	spk::EngineHeadless engine;
	spk::Entity3D a("near"), b("far");
	auto &nearBox = a.addComponent<spk::BoxCollider>();
	auto &farBox = b.addComponent<spk::BoxCollider>();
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
	const auto far = engine.raycast(ray, filter);
	ASSERT_TRUE(far);
	EXPECT_EQ(far->participant.collider, &farBox);
	a.addLayer("raycast-far");
	const auto near = engine.raycast(ray, filter);
	ASSERT_TRUE(near);
	EXPECT_EQ(near->participant.collider, &nearBox);
	a.removeTag("raycast-target");
	EXPECT_EQ(engine.raycastAll(ray, filter).size(), 1u);
	b.deactivate();
	EXPECT_FALSE(engine.raycastAny(ray, filter));
	b.activate();
	b.transform().place({3, 0, -6});
	EXPECT_FALSE(engine.raycastAny(ray, filter));
	b.transform().place({0, 0, -6});
	EXPECT_TRUE(engine.raycastAny(ray, filter));
	engine.removeEntity(&b);
	EXPECT_FALSE(engine.raycastAny(ray, filter));
	engine.addEntity(&b);
	EXPECT_TRUE(engine.raycastAny(ray, filter));
	filter.layers = spk::CategoryMask{};
	EXPECT_FALSE(engine.raycastAny(ray, filter));
}

TEST(RaycastIntegrationTest, SeededSphereSceneMatchesIndependentExhaustiveReference)
{
	spk::EngineHeadless engine;
	std::vector<std::unique_ptr<spk::Entity3D>> objects;
	std::vector<spk::Vector3> centers;
	std::vector<const spk::Collider *> colliders;
	for (int y = 0; y < 5; ++y)
	{
		for (int x = 0; x < 5; ++x)
		{
			for (int z = 0; z < 5; ++z)
			{
				auto object = std::make_unique<spk::Entity3D>("reference sphere");
				auto &sphere = object->addComponent<spk::SphereCollider>();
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
			const double remaining = 0.25 - dx * dx - dy * dy;
			if (remaining >= 0)
			{
				const double distance = origin.z - centers[j].z - std::sqrt(remaining);
				if (distance >= 0 && distance <= ray.length())
				{
					reference.emplace_back(distance, j);
				}
			}
		}
		std::sort(reference.begin(), reference.end());
		const auto all = engine.raycastAll(ray);
		ASSERT_EQ(all.size(), reference.size());
		for (std::size_t j = 0; j < all.size(); ++j)
		{
			EXPECT_NEAR(all[j].distance, reference[j].first, 1e-9);
			EXPECT_EQ(all[j].participant.collider, colliders[reference[j].second]);
		}
		const auto closest = engine.raycast(ray);
		EXPECT_EQ(closest.has_value(), !reference.empty());
		EXPECT_EQ(engine.raycastAny(ray), !reference.empty());
		if (closest && !reference.empty())
		{
			EXPECT_EQ(closest->participant.collider, colliders[reference.front().second]);
		}
	}
}
