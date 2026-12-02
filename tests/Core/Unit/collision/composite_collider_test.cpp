#include <gtest/gtest.h>

#include <limits>
#include <random>
#include <stdexcept>

#include "collision/composite_collider.hpp"
#include "engine/engine_headless.hpp"

namespace
{
	using Composite = spk::CompositeCollider;
	using Bounds = spk::Geometry::AxisAlignedBox;
	using spk::Matrix4x4;
	using spk::Vector3;

	std::size_t count(const spk::EngineHeadless &engine, const Bounds &bounds)
	{
		std::size_t hits = 0;
		EXPECT_TRUE(engine.queryColliders(bounds, [&](const spk::Collider &) {
			++hits;
			return true;
		}));
		return hits;
	}

	void expectNear(const Vector3 &actual, const Vector3 &expected)
	{
		EXPECT_NEAR(actual.x, expected.x, 0.0001f);
		EXPECT_NEAR(actual.y, expected.y, 0.0001f);
		EXPECT_NEAR(actual.z, expected.z, 0.0001f);
	}
}

TEST(CompositeColliderTest, EmptyAndMixedGeometry)
{
	Composite composite;
	EXPECT_FALSE(composite.hasGeometry());
	EXPECT_THROW(static_cast<void>(composite.boundingBox()), std::logic_error);
	composite.addChild({Composite::Box{{}, {2, 4, 6}}});
	EXPECT_EQ(composite.boundingBox(), (Bounds{{-1, -2, -3}, {1, 2, 3}}));
	composite.addChild({Composite::Sphere{{}, 2}, Matrix4x4::translation({5, 0, 0})});
	composite.addChild({Composite::Capsule{{}, 1, 2}, Matrix4x4::translation({0, -4, 0})});
	EXPECT_EQ(composite.boundingBox(), (Bounds{{-1, -7, -3}, {7, 2, 3}}));
	composite.removeChild(1);
	EXPECT_EQ(composite.boundingBox(), (Bounds{{-1, -7, -3}, {1, 2, 3}}));
	composite.clear();
	EXPECT_FALSE(composite.hasGeometry());
	EXPECT_THROW(static_cast<void>(composite.boundingBox()), std::logic_error);
}

TEST(CompositeColliderTest, EditsAndBatchNotification)
{
	Composite composite;
	int editions = 0;
	auto contract = composite.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	composite.setChildren({{Composite::Box{}}, {Composite::Sphere{}}, {Composite::Capsule{}}});
	EXPECT_EQ(editions, 1);
	auto child = composite.children()[1];
	composite.setChild(1, child);
	EXPECT_EQ(editions, 1);
	child.shape = Composite::Sphere{{}, 4};
	composite.setChild(1, child);
	EXPECT_EQ(editions, 2);
	EXPECT_EQ(composite.boundingBox(), (Bounds{{-4, -4, -4}, {4, 4, 4}}));
	child.enabled = false;
	composite.setChild(1, child);
	EXPECT_EQ(composite.boundingBox(), (Bounds{{-0.5f, -1, -0.5f}, {0.5f, 1, 0.5f}}));
	composite.setChildren({child});
	EXPECT_FALSE(composite.hasGeometry());
	EXPECT_EQ(editions, 4);
	composite.clear();
	composite.clear();
	EXPECT_EQ(editions, 5);
}

TEST(CompositeColliderTest, InvalidChildEditsPreserveGeometry)
{
	Composite composite;
	composite.addChild({Composite::Box{}});
	const auto original = composite.boundingBox();
	EXPECT_THROW(composite.addChild({Composite::Sphere{{}, -1}}), std::invalid_argument);
	EXPECT_THROW(composite.setChild(0, {Composite::Box{{}, {-1, 1, 1}}}), std::invalid_argument);
	auto transform = Matrix4x4::identity();
	transform[0][3] = 1;
	EXPECT_THROW(composite.setChild(0, {Composite::Box{}, transform}), std::invalid_argument);
	transform = Matrix4x4::identity();
	transform[3][0] = std::numeric_limits<float>::infinity();
	EXPECT_THROW(composite.addChild({Composite::Capsule{}, transform}), std::invalid_argument);
	EXPECT_THROW(composite.setChildren({{Composite::Box{}}, {Composite::Capsule{{}, 1, -1}}}), std::invalid_argument);
	EXPECT_THROW(composite.removeChild(99), std::out_of_range);
	EXPECT_EQ(composite.children().size(), 1u);
	EXPECT_EQ(composite.boundingBox(), original);
}

TEST(CompositeColliderTest, AffineChildAndParentTransforms)
{
	spk::Entity3D parent("parent");
	spk::Entity3D entity("entity", &parent);
	auto &composite = entity.addComponent<Composite>();
	composite.addChild({Composite::Sphere{{}, 1}, Matrix4x4::rotation(Vector3{0, 0, 45}) * Matrix4x4::scale({-2, 2, 2})});
	parent.transform().rescale({2, 3, 4});
	parent.transform().place({10, 20, 30});
	expectNear(composite.boundingBox().minimum, {6, 14, 22});
	expectNear(composite.boundingBox().maximum, {14, 26, 38});
	composite.setChild(0, {Composite::Box{{}, {0, 0, 0}}, Matrix4x4::translation({1, 2, 3})});
	EXPECT_EQ(composite.boundingBox(), (Bounds{{12, 26, 42}, {12, 26, 42}}));
}

TEST(CompositeColliderTest, RandomizedBoxCornerOracle)
{
	Composite composite;
	std::mt19937 random(9341);
	std::uniform_real_distribution<float> distribution(-3, 3);
	std::vector<Composite::Child> children;
	Bounds oracle{};
	bool first = true;
	for (int i = 0; i < 128; ++i)
	{
		const Vector3 center{distribution(random), distribution(random), distribution(random)};
		const Vector3 size{2, 4, 6};
		const auto matrix = Matrix4x4::translation({distribution(random), distribution(random), distribution(random)}) *
							Matrix4x4::rotation(Vector3{distribution(random) * 50, distribution(random) * 50, distribution(random) * 50}) *
							Matrix4x4::scale({distribution(random), distribution(random), distribution(random)});
		children.push_back({Composite::Box{center, size}, matrix});
		for (int x : {-1, 1})
		{
			for (int y : {-1, 1})
			{
				for (int z : {-1, 1})
				{
					const auto point = matrix * spk::Vector4{center.x + x, center.y + y * 2, center.z + z * 3, 1};
					const Vector3 p{point.x, point.y, point.z};
					const Bounds pointBounds{p, p};
					oracle = first ? pointBounds : oracle.merged(pointBounds);
					first = false;
				}
			}
		}
	}
	composite.setChildren(std::move(children));
	expectNear(composite.boundingBox().minimum, oracle.minimum);
	expectNear(composite.boundingBox().maximum, oracle.maximum);
}

TEST(CompositeColliderTest, EngineMembershipAndEmptyTransitions)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	auto &composite = entity.addComponent<Composite>();
	engine.addEntity(&entity);
	const Bounds origin{{-1, -1, -1}, {1, 1, 1}};
	EXPECT_EQ(engine.registeredColliderCount(), 0u);
	composite.setChildren({{Composite::Box{}, Matrix4x4::translation({-3, 0, 0})}, {Composite::Sphere{}, Matrix4x4::translation({3, 0, 0})}});
	EXPECT_EQ(engine.registeredColliderCount(), 1u);
	EXPECT_EQ(count(engine, origin), 1u);
	EXPECT_FALSE(composite.childBoundingBox(0).overlaps(origin));
	EXPECT_FALSE(composite.childBoundingBox(1).overlaps(origin));
	composite.deactivate();
	EXPECT_EQ(count(engine, origin), 0u);
	EXPECT_EQ(engine.registeredColliderCount(), 1u);
	composite.activate();
	entity.deactivate();
	EXPECT_EQ(count(engine, origin), 0u);
	entity.activate();
	entity.transform().move({10, 0, 0});
	EXPECT_EQ(count(engine, origin), 0u);
	entity.transform().move({-10, 0, 0});
	EXPECT_EQ(count(engine, origin), 1u);
	composite.clear();
	EXPECT_EQ(engine.registeredColliderCount(), 0u);
	composite.addChild({Composite::Capsule{}});
	EXPECT_EQ(count(engine, origin), 1u);
	engine.removeEntity(&entity);
	EXPECT_EQ(engine.registeredColliderCount(), 0u);
}

TEST(CompositeColliderTest, InvalidWorldBoundsRecover)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	auto &composite = entity.addComponent<Composite>();
	composite.addChild({Composite::Sphere{{}, 2}});
	engine.addEntity(&entity);
	EXPECT_THROW(entity.transform().rescale({(std::numeric_limits<float>::max)(), 1, 1}), std::invalid_argument);
	EXPECT_EQ(engine.registeredColliderCount(), 0u);
	entity.transform().rescale({1, 1, 1});
	EXPECT_EQ(engine.registeredColliderCount(), 1u);
	EXPECT_EQ(composite.boundingBox(), (Bounds{{-2, -2, -2}, {2, 2, 2}}));
}

TEST(CompositeColliderTest, EngineDestroyedBeforeEntity)
{
	spk::Entity3D entity("entity");
	auto &composite = entity.addComponent<Composite>();
	composite.addChild({Composite::Box{}});
	{
		spk::EngineHeadless engine;
		engine.addEntity(&entity);
		EXPECT_EQ(engine.registeredColliderCount(), 1u);
	}
	composite.clear();
	composite.addChild({Composite::Sphere{}});
	EXPECT_TRUE(composite.boundingBox().isValid());
}

TEST(CompositeColliderTest, CategoryFilteringAndOwnerDestruction)
{
	spk::EngineHeadless engine;
	Composite composite;
	composite.addChild({Composite::Sphere{}});
	const Bounds origin{{-1, -1, -1}, {1, 1, 1}};
	{
		spk::Entity3D entity("entity");
		entity.addLayer("composite-test-layer");
		entity.addTag("composite-test-tag");
		composite.attach(&entity);
		engine.addEntity(&entity);
		const spk::Geometry::BVH::Filter filter{entity.layerMask(), entity.tagMask()};
		const auto filteredCount = [&]() {
			std::size_t hits = 0;
			engine.queryColliders(origin, filter, [&](const spk::Collider &) {
				++hits;
				return true;
			});
			return hits;
		};
		EXPECT_EQ(filteredCount(), 1u);
		entity.removeTag("composite-test-tag");
		EXPECT_EQ(filteredCount(), 0u);
		entity.addTag("composite-test-tag");
		EXPECT_EQ(filteredCount(), 1u);
		composite.setChild(0, {Composite::Sphere{}, Matrix4x4::identity(), false});
		EXPECT_EQ(engine.registeredColliderCount(), 0u);
		composite.setChild(0, {Composite::Sphere{}});
		EXPECT_EQ(filteredCount(), 1u);
	}
	EXPECT_EQ(engine.registeredColliderCount(), 0u);
	EXPECT_EQ(composite.owner(), nullptr);
	EXPECT_TRUE(composite.boundingBox().isValid());
}

TEST(CompositeColliderTest, AncestorTransformAndChildEditsReachIndex)
{
	spk::EngineHeadless engine;
	spk::Entity3D parent("parent");
	spk::Entity3D entity("entity", &parent);
	auto &composite = entity.addComponent<Composite>();
	composite.addChild({Composite::Box{}});
	engine.addEntity(&parent);
	const Bounds origin{{-1, -1, -1}, {1, 1, 1}};
	EXPECT_EQ(count(engine, origin), 1u);
	parent.transform().place({10, 0, 0});
	EXPECT_EQ(count(engine, origin), 0u);
	composite.setChild(0, {Composite::Box{}, Matrix4x4::translation({-10, 0, 0})});
	EXPECT_EQ(count(engine, origin), 1u);
	EXPECT_EQ(engine.registeredColliderCount(), 1u);
	parent.deactivate();
	EXPECT_EQ(count(engine, origin), 0u);
	parent.activate();
	EXPECT_EQ(count(engine, origin), 1u);
}

TEST(CompositeColliderTest, LargeSmallAndBoundaryBounds)
{
	Composite composite;
	composite.addChild({Composite::Sphere{{1e20f, 0, 0}, 1e15f}});
	const auto large = composite.boundingBox();
	EXPECT_TRUE(large.isValid());
	EXPECT_LT(large.minimum.x, 1e20f);
	EXPECT_GT(large.maximum.x, 1e20f);
	composite.setChild(0, {Composite::Capsule{{}, 1e-20f, 1e-20f}, Matrix4x4::scale({-2, 0, 3})});
	const auto small = composite.boundingBox();
	EXPECT_LT(small.minimum.x, 0);
	EXPECT_GT(small.maximum.z, 0);
	EXPECT_EQ(small.minimum.y, 0);
	EXPECT_EQ(small.maximum.y, 0);
	EXPECT_TRUE(small.overlaps({small.maximum, small.maximum}));
}
