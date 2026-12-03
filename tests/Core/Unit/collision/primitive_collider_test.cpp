#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <stdexcept>

#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "engine/engine_headless.hpp"
#include "system/services.hpp"

namespace
{
	using Box = spk::Geometry::AxisAlignedBox;
	using spk::Vector3;

	void expectBounds(const Box &actual, const Box &expected)
	{
		EXPECT_NEAR(actual.minimum.x, expected.minimum.x, 0.0001f);
		EXPECT_NEAR(actual.minimum.y, expected.minimum.y, 0.0001f);
		EXPECT_NEAR(actual.minimum.z, expected.minimum.z, 0.0001f);
		EXPECT_NEAR(actual.maximum.x, expected.maximum.x, 0.0001f);
		EXPECT_NEAR(actual.maximum.y, expected.maximum.y, 0.0001f);
		EXPECT_NEAR(actual.maximum.z, expected.maximum.z, 0.0001f);
	}

	std::size_t count(const spk::EngineHeadless &engine, const Box &bounds)
	{
		std::size_t result = 0;
		EXPECT_TRUE(spk::services(&engine)->colliders.lock()->query(bounds, [&](const spk::Collider &) {
			++result;
			return true;
		}));
		return result;
	}
}

TEST(PrimitiveColliderTest, DetachedDefaultsAndShapeEditions)
{
	spk::BoxCollider box;
	spk::SphereCollider sphere;
	spk::CapsuleCollider capsule;
	expectBounds(box.boundingBox(), {{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}});
	expectBounds(sphere.boundingBox(), box.boundingBox());
	expectBounds(capsule.boundingBox(), {{-0.5f, -1.0f, -0.5f}, {0.5f, 1.0f, 0.5f}});

	box.setCenter({2, 3, 4});
	box.setSize({2, 4, 6});
	expectBounds(box.boundingBox(), {{1, 1, 1}, {3, 5, 7}});
	sphere.setCenter({2, 3, 4});
	sphere.setRadius(2);
	expectBounds(sphere.boundingBox(), {{0, 1, 2}, {4, 5, 6}});
	capsule.setCenter({2, 3, 4});
	capsule.setRadius(1);
	capsule.setHalfSegmentLength(2);
	expectBounds(capsule.boundingBox(), {{1, 0, 3}, {3, 6, 5}});
}

TEST(PrimitiveColliderTest, InvalidLocalGeometryPreservesStateAndDoesNotNotify)
{
	spk::BoxCollider box;
	spk::SphereCollider sphere;
	spk::CapsuleCollider capsule;
	const float infinity = std::numeric_limits<float>::infinity();
	const float nan = std::numeric_limits<float>::quiet_NaN();
	int editions = 0;
	auto contract = box.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	EXPECT_THROW(box.setSize({-1, 1, 1}), std::invalid_argument);
	EXPECT_THROW(box.setCenter({nan, 0, 0}), std::invalid_argument);
	EXPECT_THROW(sphere.setRadius(infinity), std::invalid_argument);
	EXPECT_THROW(sphere.setCenter({0, infinity, 0}), std::invalid_argument);
	EXPECT_THROW(capsule.setRadius(-1), std::invalid_argument);
	EXPECT_THROW(capsule.setHalfSegmentLength(nan), std::invalid_argument);
	box.setSize(box.size());
	box.setCenter(box.center());
	EXPECT_EQ(editions, 0);
	EXPECT_EQ(box.size(), Vector3(1, 1, 1));
	EXPECT_EQ(sphere.radius(), 0.5f);
	EXPECT_EQ(capsule.halfSegmentLength(), 0.5f);
	box.setSize({0, 0, 0});
	EXPECT_EQ(editions, 1);
	expectBounds(box.boundingBox(), {{0, 0, 0}, {0, 0, 0}});
	capsule.setHalfSegmentLength(0);
	expectBounds(capsule.boundingBox(), sphere.boundingBox());
}

TEST(PrimitiveColliderTest, RotationTranslationAndSignedNonUniformScale)
{
	spk::Entity3D entity("entity");
	auto &box = entity.addComponent<spk::BoxCollider>();
	auto &sphere = entity.addComponent<spk::SphereCollider>();
	auto &capsule = entity.addComponent<spk::CapsuleCollider>();
	box.setSize({2, 4, 6});
	sphere.setRadius(1);
	capsule.setRadius(1);
	capsule.setHalfSegmentLength(2);
	entity.transform().rescale({-2, 3, 4});
	entity.transform().setEulerRotation({0, 0, 90});
	entity.transform().place({10, 20, 30});
	expectBounds(box.boundingBox(), {{4, 18, 18}, {16, 22, 42}});
	expectBounds(sphere.boundingBox(), {{7, 18, 26}, {13, 22, 34}});
	expectBounds(capsule.boundingBox(), {{1, 18, 26}, {19, 22, 34}});
	entity.transform().rescale({0, 0, 0});
	const Box point{{10, 20, 30}, {10, 20, 30}};
	expectBounds(box.boundingBox(), point);
	expectBounds(sphere.boundingBox(), point);
	expectBounds(capsule.boundingBox(), point);
}

TEST(PrimitiveColliderTest, HierarchicalShearUsesFullAffineTransform)
{
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	auto &box = child.addComponent<spk::BoxCollider>();
	auto &sphere = child.addComponent<spk::SphereCollider>();
	auto &capsule = child.addComponent<spk::CapsuleCollider>();
	parent.transform().rescale({2, 1, 3});
	child.transform().setEulerRotation({0, 0, 45});
	box.setSize({2, 2, 2});
	sphere.setRadius(1);
	capsule.setRadius(1);
	capsule.setHalfSegmentLength(1);
	const float root2 = std::sqrt(2.0f);
	const float halfRoot2 = root2 * 0.5f;
	expectBounds(box.boundingBox(), {{-2 * root2, -root2, -3}, {2 * root2, root2, 3}});
	expectBounds(sphere.boundingBox(), {{-2, -1, -3}, {2, 1, 3}});
	expectBounds(capsule.boundingBox(), {{-2 - root2, -1 - halfRoot2, -3}, {2 + root2, 1 + halfRoot2, 3}});
	parent.transform().move({10, 0, 0});
	EXPECT_NEAR(sphere.boundingBox().minimum.x, 8, 0.0001f);
}

TEST(PrimitiveColliderTest, EngineQueriesTrackShapeAndTransformEditions)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	auto &box = entity.addComponent<spk::BoxCollider>();
	auto &sphere = entity.addComponent<spk::SphereCollider>();
	auto &capsule = entity.addComponent<spk::CapsuleCollider>();
	engine.addEntity(&entity);
	const Box origin{{-1, -1, -1}, {1, 1, 1}};
	EXPECT_EQ(spk::services(&engine)->colliders.lock()->count(), 3u);
	EXPECT_EQ(count(engine, origin), 3u);
	box.setCenter({10, 0, 0});
	sphere.setCenter({20, 0, 0});
	capsule.setCenter({30, 0, 0});
	EXPECT_EQ(count(engine, origin), 0u);
	EXPECT_EQ(count(engine, {{9, -1, -1}, {11, 1, 1}}), 1u);
	entity.transform().place({-10, 0, 0});
	EXPECT_EQ(count(engine, origin), 1u);
	box.deactivate();
	EXPECT_EQ(count(engine, origin), 0u);
	box.activate();
	EXPECT_EQ(count(engine, origin), 1u);
	engine.removeEntity(&entity);
	EXPECT_EQ(spk::services(&engine)->colliders.lock()->count(), 0u);
}

TEST(PrimitiveColliderTest, InvalidWorldBoundsDetachAndRecover)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	auto &sphere = entity.addComponent<spk::SphereCollider>();
	engine.addEntity(&entity);
	const float largest = (std::numeric_limits<float>::max)();
	sphere.setRadius(2);
	EXPECT_THROW(entity.transform().rescale({largest, 1, 1}), std::invalid_argument);
	EXPECT_EQ(spk::services(&engine)->colliders.lock()->count(), 0u);
	entity.transform().rescale({1, 1, 1});
	EXPECT_EQ(spk::services(&engine)->colliders.lock()->count(), 1u);
	expectBounds(sphere.boundingBox(), {{-2, -2, -2}, {2, 2, 2}});
}
