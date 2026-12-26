#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <stdexcept>

#include "../../../../tests/common/collision/mesh_fixtures.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"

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

	std::size_t count(const spk::Simulation &engine, const Box &bounds)
	{
		std::size_t result = 0;
		EXPECT_TRUE(spk::services(&engine)->colliders->query(bounds, [&](const spk::Collider &) {
			++result;
			return true;
		}));
		return result;
	}
}

TEST(MeshColliderBoundsTest, DetachedBindingAndReplacement)
{
	spk::MeshCollider collider;
	EXPECT_FALSE(collider.hasGeometry());
	collider.bind(spk::Geometry::Primitives::box({2, 3, 4}, {2, 4, 6}));
	expectBounds(collider.boundingBox(), {{1, 1, 1}, {3, 5, 7}});
	collider.bind(spk::Geometry::Primitives::sphere({2, 3, 4}, 2));
	expectBounds(collider.boundingBox(), {{0, 1, 2}, {4, 5, 6}});
	collider.bind(spk::Geometry::Primitives::capsule({2, 3, 4}, 1, 2));
	expectBounds(collider.boundingBox(), {{1, 0, 3}, {3, 6, 5}});
	collider.unbind();
	EXPECT_FALSE(collider.hasGeometry());
}

TEST(MeshColliderBoundsTest, InvalidFactoryDoesNotReplaceBoundMesh)
{
	spk::MeshCollider collider;
	collider.bind(spk::Geometry::Primitives::cube({}, 1));
	const auto previous = collider.boundingBox();
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	EXPECT_THROW(collider.bind(spk::Geometry::Primitives::cube({}, -1)), std::invalid_argument);
	EXPECT_EQ(editions, 0);
	expectBounds(collider.boundingBox(), previous);
}

TEST(MeshColliderBoundsTest, SignedScaleAndRotationConservativelyTransformLocalBounds)
{
	spk::Entity3D entity("entity");
	auto &box = sparkle_test::collision::addMesh(entity, sparkle_test::collision::Box{{}, {2, 4, 6}});
	auto &sphere = sparkle_test::collision::addMesh(entity, sparkle_test::collision::Sphere{{}, 1});
	auto &capsule = sparkle_test::collision::addMesh(entity, sparkle_test::collision::Capsule{{}, 1, 2});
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

TEST(MeshColliderBoundsTest, HierarchicalShearTransformsMeshLocalAABB)
{
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	auto &box = sparkle_test::collision::addMesh(child, sparkle_test::collision::Box{{}, {2, 2, 2}});
	auto &sphere = sparkle_test::collision::addMesh(child, sparkle_test::collision::Sphere{{}, 1});
	parent.transform().rescale({2, 1, 3});
	child.transform().setEulerRotation({0, 0, 45});
	const float root2 = std::sqrt(2.0f);
	expectBounds(box.boundingBox(), {{-2 * root2, -root2, -3}, {2 * root2, root2, 3}});
	expectBounds(sphere.boundingBox(), box.boundingBox());
	parent.transform().move({10, 0, 0});
	EXPECT_NEAR(sphere.boundingBox().minimum.x, 10 - 2 * root2, 0.0001f);
}

TEST(MeshColliderBoundsTest, EngineQueriesTrackMeshReplacement)
{
	spk::Simulation engine;
	spk::Entity3D entity("entity");
	auto &box = sparkle_test::collision::addMesh(entity, sparkle_test::collision::Box{});
	auto &sphere = sparkle_test::collision::addMesh(entity, sparkle_test::collision::Sphere{});
	auto &capsule = sparkle_test::collision::addMesh(entity, sparkle_test::collision::Capsule{});
	engine.addEntity(&entity);
	const Box origin{{-1, -1, -1}, {1, 1, 1}};
	EXPECT_EQ(count(engine, origin), 3u);
	box.bind(sparkle_test::collision::Box{{10, 0, 0}});
	sphere.bind(sparkle_test::collision::Sphere{{20, 0, 0}});
	capsule.bind(sparkle_test::collision::Capsule{{30, 0, 0}});
	EXPECT_EQ(count(engine, origin), 0u);
	entity.transform().place({-10, 0, 0});
	EXPECT_EQ(count(engine, origin), 1u);
	box.deactivate();
	EXPECT_EQ(count(engine, origin), 0u);
	box.activate();
	EXPECT_EQ(count(engine, origin), 1u);
	engine.removeEntity(&entity);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
}

TEST(MeshColliderBoundsTest, InvalidWorldBoundsDetachAndRecover)
{
	spk::Simulation engine;
	spk::Entity3D entity("entity");
	auto &collider = sparkle_test::collision::addMesh(entity, sparkle_test::collision::Box{{}, {4, 4, 4}});
	engine.addEntity(&entity);
	const float largest = (std::numeric_limits<float>::max)();
	EXPECT_THROW(entity.transform().rescale({largest, 1, 1}), std::invalid_argument);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
	entity.transform().rescale({1, 1, 1});
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	expectBounds(collider.boundingBox(), {{-2, -2, -2}, {2, 2, 2}});
}
