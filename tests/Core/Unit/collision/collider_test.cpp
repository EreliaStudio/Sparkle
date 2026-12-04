#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "collision/collider.hpp"
#include "collision/sphere_collider.hpp"
#include "design_pattern/trait/updatable_trait.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"
#include "system/services.hpp"

namespace
{
	// A test-only implementation; no concrete collider is shipped by Core.
	class TestCollider final : public spk::Collider
	{
	private:
		spk::Geometry::AxisAlignedBox _bounds;

	public:
		explicit TestCollider(const std::string &name = "Test collider") :
			Collider(name)
		{
		}

		[[nodiscard]] spk::Geometry::AxisAlignedBox _computeBoundingBox() const override
		{
			return _bounds;
		}

		void edit()
		{
			_notifyEdition();
		}
	};

	// World bounds are calculated from the current transform at sampling time.
	class WorldCollider final : public spk::Collider
	{
	private:
		spk::Geometry::AxisAlignedBox _localBounds{{0, 0, 0}, {1, 1, 1}};

	public:
		mutable std::size_t reads = 0;

		[[nodiscard]] spk::Geometry::AxisAlignedBox _computeBoundingBox() const override
		{
			++reads;
			const auto position = owner() == nullptr ? spk::Vector3{} : owner()->transform().position(spk::ReferenceFrame::World);
			return {_localBounds.minimum + position, _localBounds.maximum + position};
		}

		void setLocalBounds(const spk::Geometry::AxisAlignedBox &bounds)
		{
			_localBounds = bounds;
			_notifyEdition();
		}
	};

	std::size_t countCollider(const spk::Geometry::BVH &tree, const spk::Geometry::AxisAlignedBox &bounds, const spk::Collider &collider)
	{
		std::size_t count = 0;
		tree.query(bounds, [&](const spk::Geometry::BVH::Leaf &leaf) {
			count += &leaf == static_cast<const spk::Geometry::BVH::Leaf *>(&collider);
			return true;
		});
		return count;
	}

	static_assert(std::is_abstract_v<spk::Collider>);
	static_assert(std::is_base_of_v<spk::Component3D, spk::Collider>);
	static_assert(std::is_base_of_v<spk::Geometry::BVH::Leaf, spk::Collider>);
	static_assert(!std::is_base_of_v<spk::UpdatableTrait, spk::Collider>);
	static_assert(std::has_virtual_destructor_v<spk::Collider>);
}

TEST(ColliderTest, DetachedConstructionPreservesComponentTraits)
{
	TestCollider collider("Named collider");
	const spk::Collider &view = collider;
	EXPECT_EQ(view.name(), "Named collider");
	EXPECT_EQ(view.owner(), nullptr);
	EXPECT_EQ(view.context(), nullptr);
	EXPECT_TRUE(view.isActive());
}

TEST(ColliderTest, EntityOwnsColliderAsComponentWithoutSystem)
{
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<TestCollider>();
	EXPECT_EQ(collider.owner(), &entity);
	EXPECT_EQ(entity.getComponent<spk::Collider>(), &collider);
	EXPECT_EQ(collider.context(), nullptr);
}

TEST(ColliderTest, EngineContextFollowsOwner)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<TestCollider>();
	first.addEntity(&entity);
	EXPECT_EQ(collider.context(), &first);
	first.removeEntity(&entity);
	EXPECT_EQ(collider.context(), nullptr);
	second.addEntity(&entity);
	EXPECT_EQ(collider.context(), &second);
	second.removeEntity(&entity);
	EXPECT_EQ(collider.context(), nullptr);
}

TEST(ColliderTest, AttachmentNotificationObservesNewOwnerAndContext)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	engine.addEntity(&entity);
	TestCollider collider;
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &source) {
		++editions;
		EXPECT_EQ(&source, &collider);
		EXPECT_EQ(source.owner(), &entity);
		EXPECT_EQ(source.context(), &engine);
	});
	collider.attach(&entity);
	EXPECT_EQ(editions, 1);
}

TEST(ColliderTest, DetachedGeometryEditionNotifies)
{
	TestCollider collider;
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &source) {
		++editions;
		EXPECT_EQ(&source, &collider);
	});
	collider.edit();
	collider.edit();
	EXPECT_EQ(editions, 2);
}

TEST(ColliderTest, TranslationRotationAndScaleNotify)
{
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<TestCollider>();
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	entity.transform().place({1.0f, 2.0f, 3.0f});
	EXPECT_EQ(editions, 1);
	entity.transform().setEulerRotation({0.0f, 30.0f, 0.0f});
	EXPECT_EQ(editions, 2);
	entity.transform().rescale({2.0f, 2.0f, 2.0f});
	EXPECT_EQ(editions, 3);
}

TEST(ColliderTest, UnchangedTransformDoesNotNotify)
{
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<TestCollider>();
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	entity.transform().place({0.0f, 0.0f, 0.0f});
	entity.transform().rescale({1.0f, 1.0f, 1.0f});
	EXPECT_EQ(editions, 0);
}

TEST(ColliderTest, SameOwnerAttachmentIsNoOp)
{
	spk::Entity3D entity("entity");
	TestCollider collider;
	collider.attach(&entity);
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	collider.attach(&entity);
	collider.attach(&entity);
	EXPECT_EQ(editions, 0);
	entity.transform().move({1.0f, 0.0f, 0.0f});
	EXPECT_EQ(editions, 1);
}

TEST(ColliderTest, ReattachmentWithinSameContextReplacesSubscription)
{
	spk::EngineHeadless engine;
	spk::Entity3D first("first");
	spk::Entity3D second("second");
	engine.addEntity(&first);
	engine.addEntity(&second);
	TestCollider collider;
	collider.attach(&first);
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	collider.attach(&second);
	EXPECT_EQ(collider.owner(), &second);
	EXPECT_EQ(collider.context(), &engine);
	EXPECT_EQ(editions, 1);
	first.transform().move({1.0f, 0.0f, 0.0f});
	EXPECT_EQ(editions, 1);
	second.transform().move({1.0f, 0.0f, 0.0f});
	EXPECT_EQ(editions, 2);
}

TEST(ColliderTest, DetachStopsTransformNotifications)
{
	spk::Entity3D entity("entity");
	TestCollider collider;
	collider.attach(&entity);
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	collider.attach(nullptr);
	EXPECT_EQ(editions, 1);
	EXPECT_EQ(collider.owner(), nullptr);
	EXPECT_EQ(collider.context(), nullptr);
	entity.transform().move({1.0f, 0.0f, 0.0f});
	EXPECT_EQ(editions, 1);
	collider.attach(nullptr);
	EXPECT_EQ(editions, 1);
}

TEST(ColliderTest, InvalidOwnerPreservesAttachmentAndSubscription)
{
	spk::Entity3D entity("entity");
	spk::Entity invalid("not 3D");
	TestCollider collider;
	collider.attach(&entity);
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	EXPECT_THROW(collider.attach(&invalid), std::invalid_argument);
	EXPECT_EQ(collider.owner(), &entity);
	EXPECT_EQ(editions, 0);
	entity.transform().move({1.0f, 0.0f, 0.0f});
	EXPECT_EQ(editions, 1);
}

TEST(ColliderTest, MultipleCollidersNotifyIndependently)
{
	spk::Entity3D entity("entity");
	auto &first = entity.addComponent<TestCollider>();
	auto &second = entity.addComponent<TestCollider>();
	int firstEditions = 0;
	int secondEditions = 0;
	auto firstContract = first.subscribeToEdition([&](const spk::Collider &) {
		++firstEditions;
	});
	auto secondContract = second.subscribeToEdition([&](const spk::Collider &) {
		++secondEditions;
	});
	first.edit();
	EXPECT_EQ(firstEditions, 1);
	EXPECT_EQ(secondEditions, 0);
	entity.transform().move({1.0f, 0.0f, 0.0f});
	EXPECT_EQ(firstEditions, 2);
	EXPECT_EQ(secondEditions, 1);
}

TEST(ColliderTest, AncestorTransformEditionNotifiesCollider)
{
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	auto &collider = child.addComponent<TestCollider>();
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &source) {
		++editions;
		EXPECT_EQ(source.owner()->transform().position(spk::ReferenceFrame::World), spk::Vector3(5.0f, 0.0f, 0.0f));
	});
	parent.transform().place({5.0f, 0.0f, 0.0f});
	EXPECT_EQ(editions, 1);
}

TEST(ColliderTest, OwnerReparentingNotifies)
{
	spk::Entity3D parent("parent");
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<TestCollider>();
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	entity.setParent(parent);
	EXPECT_EQ(editions, 1);
	entity.clearParent();
	EXPECT_EQ(editions, 2);
}

TEST(ColliderTest, ResigningContractStopsNotification)
{
	TestCollider collider;
	int editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	collider.edit();
	contract.resign();
	collider.edit();
	EXPECT_EQ(editions, 1);
}

TEST(ColliderTest, DestroyingColliderInvalidatesContract)
{
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<TestCollider>();
	auto contract = collider.subscribeToEdition([](const spk::Collider &) {
	});
	entity.removeComponent(collider);
	EXPECT_FALSE(contract.isValid());
	EXPECT_EQ(entity.getComponent<spk::Collider>(), nullptr);
	EXPECT_NO_THROW(entity.transform().move({1.0f, 0.0f, 0.0f}));
}

TEST(ColliderTest, OwnerDestroyedBeforeExternalCollider)
{
	auto collider = std::make_unique<TestCollider>();
	{
		spk::Entity3D entity("entity");
		collider->attach(&entity);
	}
	EXPECT_NO_THROW(collider.reset());
}

TEST(ColliderTest, EffectiveActivationUsesInheritedComponentRules)
{
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	auto &collider = child.addComponent<TestCollider>();
	EXPECT_TRUE(collider.isEffectivelyActive());
	parent.deactivate();
	EXPECT_FALSE(collider.isEffectivelyActive());
	parent.activate();
	EXPECT_TRUE(collider.isEffectivelyActive());
	collider.deactivate();
	EXPECT_FALSE(collider.isEffectivelyActive());
}

TEST(ColliderTest, CategoryEditionsFollowOwnerAndUpdateIndexedLeaf)
{
	spk::Entity3D first("first");
	spk::Entity3D second("second");
	first.setLayers({"collision-test-layer"});
	second.setTags({"collision-test-tag"});
	TestCollider collider;
	collider.attach(&first);
	spk::Geometry::BVH tree;
	tree.insert(collider);
	EXPECT_EQ(collider.layerMask(), first.layerMask());
	EXPECT_TRUE(collider.tagMask().none());
	first.setTags({"collision-test-tag"});
	EXPECT_EQ(collider.tagMask(), second.tagMask());
	int hits = 0;
	tree.query(collider.boundingBox(), {first.layerMask(), second.tagMask()}, [&](const spk::Geometry::BVH::Leaf &) {
		++hits;
		return true;
	});
	EXPECT_EQ(hits, 1);
	collider.attach(&second);
	EXPECT_TRUE(collider.layerMask().none());
	first.setLayers({"collision-test-other"});
	EXPECT_TRUE(collider.layerMask().none());
	collider.attach(nullptr);
	EXPECT_TRUE(collider.tagMask().none());
}

TEST(ColliderTest, IndividualOwnerCategoryEditsRefreshAllAttachedColliders)
{
	spk::Entity3D entity("entity");
	auto &first = entity.addComponent<TestCollider>();
	auto &second = entity.addComponent<TestCollider>();
	spk::Geometry::BVH tree;
	tree.insert(first);
	tree.insert(second);
	entity.addLayer("collision-shared-layer");
	entity.addTag("collision-shared-tag");
	EXPECT_EQ(first.layerMask(), entity.layerMask());
	EXPECT_EQ(first.tagMask(), entity.tagMask());
	EXPECT_EQ(second.layerMask(), entity.layerMask());
	EXPECT_EQ(second.tagMask(), entity.tagMask());
	const spk::Geometry::BVH::Filter filter{entity.layerMask(), entity.tagMask()};
	const auto count = [&]() {
		int hits = 0;
		tree.query(first.boundingBox(), filter, [&](const spk::Geometry::BVH::Leaf &) {
			++hits;
			return true;
		});
		return hits;
	};
	EXPECT_EQ(count(), 2);
	entity.removeTag("collision-shared-tag");
	EXPECT_EQ(count(), 0);
	entity.addTag("collision-shared-tag");
	EXPECT_EQ(count(), 2);
	entity.removeLayer("collision-shared-layer");
	EXPECT_EQ(count(), 0);
}

TEST(ColliderTest, TransformEditionUpdatesIndexBeforeNotifyingSubscribers)
{
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<WorldCollider>();
	spk::Geometry::BVH tree;
	tree.insert(collider);
	const spk::Geometry::AxisAlignedBox previous{{0, 0, 0}, {1, 1, 1}};
	const spk::Geometry::AxisAlignedBox next{{10, 0, 0}, {11, 1, 1}};
	ASSERT_EQ(countCollider(tree, previous, collider), 1u);
	std::size_t editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
		EXPECT_EQ(countCollider(tree, previous, collider), 0u);
		EXPECT_EQ(countCollider(tree, next, collider), 1u);
	});
	entity.transform().place({10, 0, 0});
	EXPECT_EQ(editions, 1u);
	EXPECT_EQ(collider.reads, 2u);
	EXPECT_TRUE(tree.contains(collider));
}

TEST(ColliderTest, AncestorAndLocalGeometryEditionsRefreshIndexedBounds)
{
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	auto &collider = child.addComponent<WorldCollider>();
	spk::Geometry::BVH tree;
	tree.insert(collider);
	parent.transform().place({10, 0, 0});
	EXPECT_EQ(countCollider(tree, {{0, 0, 0}, {1, 1, 1}}, collider), 0u);
	EXPECT_EQ(countCollider(tree, {{10, 0, 0}, {11, 1, 1}}, collider), 1u);
	collider.setLocalBounds({{5, 0, 0}, {6, 1, 1}});
	EXPECT_EQ(countCollider(tree, {{10, 0, 0}, {11, 1, 1}}, collider), 0u);
	EXPECT_EQ(countCollider(tree, {{15, 0, 0}, {16, 1, 1}}, collider), 1u);
	EXPECT_EQ(collider.reads, 3u);
}

TEST(ColliderTest, ReattachmentRefreshesBoundsAndReplacesTransformSubscription)
{
	spk::Entity3D first("first");
	spk::Entity3D second("second");
	second.transform().place({20, 0, 0});
	WorldCollider collider;
	collider.attach(&first);
	spk::Geometry::BVH tree;
	tree.insert(collider);
	collider.attach(&second);
	EXPECT_EQ(countCollider(tree, {{0, 0, 0}, {1, 1, 1}}, collider), 0u);
	EXPECT_EQ(countCollider(tree, {{20, 0, 0}, {21, 1, 1}}, collider), 1u);
	first.transform().place({30, 0, 0});
	EXPECT_EQ(collider.reads, 2u);
	collider.attach(nullptr);
	EXPECT_EQ(countCollider(tree, {{20, 0, 0}, {21, 1, 1}}, collider), 0u);
	EXPECT_EQ(countCollider(tree, {{0, 0, 0}, {1, 1, 1}}, collider), 1u);
	second.transform().place({40, 0, 0});
	EXPECT_EQ(collider.reads, 3u);
}

TEST(ColliderTest, CategoryEditionsDoNotSampleBoundingBox)
{
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<WorldCollider>();
	spk::Geometry::BVH tree;
	tree.insert(collider);
	std::size_t editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
	});
	entity.addLayer("geometry-independent-layer");
	entity.addTag("geometry-independent-tag");
	entity.removeLayer("geometry-independent-layer");
	EXPECT_EQ(editions, 3u);
	EXPECT_EQ(collider.reads, 1u);
	EXPECT_EQ(collider.layerMask(), entity.layerMask());
	EXPECT_EQ(collider.tagMask(), entity.tagMask());
}

TEST(ColliderTest, AutomaticMembershipAcrossIndependentEngines)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<WorldCollider>();
	const spk::Geometry::AxisAlignedBox bounds{{0, 0, 0}, {1, 1, 1}};
	const auto count = [&](const spk::EngineHeadless &engine) {
		std::size_t hits = 0;
		spk::services(&engine)->colliders->query(bounds, [&](const spk::Collider &candidate) {
			EXPECT_EQ(&candidate, &collider);
			++hits;
			return true;
		});
		return hits;
	};
	EXPECT_EQ(count(first), 0u);
	first.addEntity(&entity);
	EXPECT_EQ(spk::services(&first)->colliders->count(), 1u);
	EXPECT_EQ(count(first), 1u);
	EXPECT_EQ(count(second), 0u);
	first.addEntity(&entity);
	EXPECT_EQ(spk::services(&first)->colliders->count(), 1u);
	second.addEntity(&entity);
	EXPECT_EQ(spk::services(&first)->colliders->count(), 0u);
	EXPECT_EQ(count(first), 0u);
	EXPECT_EQ(count(second), 1u);
	second.removeEntity(&entity);
	EXPECT_EQ(spk::services(&second)->colliders->count(), 0u);
	EXPECT_EQ(count(second), 0u);
}

TEST(ColliderTest, ExistingEngineEntityAddsAndRemovesMultipleColliders)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	engine.addEntity(&entity);
	auto &first = entity.addComponent<WorldCollider>();
	auto &second = entity.addComponent<WorldCollider>();
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 2u);
	std::size_t hits = 0;
	const spk::Geometry::AxisAlignedBox bounds{{0, 0, 0}, {1, 1, 1}};
	EXPECT_FALSE(spk::services(&engine)->colliders->query(bounds, [&](const spk::Collider &) {
		++hits;
		return false;
	}));
	EXPECT_EQ(hits, 1u);
	entity.removeComponent(first);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	hits = 0;
	EXPECT_TRUE(spk::services(&engine)->colliders->query(bounds, [&](const spk::Collider &candidate) {
		EXPECT_EQ(&candidate, &second);
		++hits;
		return true;
	}));
	EXPECT_EQ(hits, 1u);
	entity.removeComponent(second);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
}

TEST(ColliderTest, ReparentingAndAncestorTransformsRefreshEngineQueries)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D left("left");
	spk::Entity3D right("right");
	spk::Entity3D child("child", &left);
	spk::Entity3D grandchild("grandchild", &child);
	first.addEntity(&left);
	second.addEntity(&right);
	left.transform().place({10, 0, 0});
	right.transform().place({40, 0, 0});
	auto &collider = grandchild.addComponent<WorldCollider>();
	const auto countAt = [&](const spk::EngineHeadless &engine, float x) {
		std::size_t hits = 0;
		spk::services(&engine)->colliders->query({{x, 0, 0}, {x + 1, 1, 1}}, [&](const spk::Collider &candidate) {
			EXPECT_EQ(&candidate, &collider);
			++hits;
			return true;
		});
		return hits;
	};
	EXPECT_EQ(countAt(first, 10), 1u);
	left.transform().place({20, 0, 0});
	EXPECT_EQ(countAt(first, 10), 0u);
	EXPECT_EQ(countAt(first, 20), 1u);
	child.setParent(right);
	EXPECT_EQ(spk::services(&first)->colliders->count(), 0u);
	EXPECT_EQ(spk::services(&second)->colliders->count(), 1u);
	EXPECT_EQ(countAt(second, 20), 0u);
	EXPECT_EQ(countAt(second, 40), 1u);
	child.clearParent();
	EXPECT_EQ(spk::services(&second)->colliders->count(), 0u);
	EXPECT_EQ(collider.context(), nullptr);
}

TEST(ColliderTest, ReattachingExternalColliderTransfersRegistration)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D left("left");
	spk::Entity3D middle("middle");
	spk::Entity3D right("right");
	first.addEntity(&left);
	first.addEntity(&middle);
	second.addEntity(&right);
	middle.transform().place({10, 0, 0});
	right.transform().place({20, 0, 0});
	WorldCollider collider;
	collider.attach(&left);
	collider.attach(&middle);
	EXPECT_EQ(spk::services(&first)->colliders->count(), 1u);
	std::size_t hits = 0;
	spk::services(&first)->colliders->query({{10, 0, 0}, {11, 1, 1}}, [&](const spk::Collider &candidate) {
		EXPECT_EQ(&candidate, &collider);
		++hits;
		return true;
	});
	EXPECT_EQ(hits, 1u);
	collider.attach(&right);
	EXPECT_EQ(spk::services(&first)->colliders->count(), 0u);
	EXPECT_EQ(spk::services(&second)->colliders->count(), 1u);
	collider.attach(nullptr);
	EXPECT_EQ(spk::services(&second)->colliders->count(), 0u);
}

TEST(ColliderTest, InactiveCollidersStayIndexedButAreExcludedFromQueries)
{
	spk::EngineHeadless engine;
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	engine.addEntity(&parent);
	auto &collider = child.addComponent<WorldCollider>();
	const auto count = [&](float x) {
		std::size_t hits = 0;
		spk::services(&engine)->colliders->query({{x, 0, 0}, {x + 1, 1, 1}}, [&](const spk::Collider &) {
			++hits;
			return true;
		});
		return hits;
	};
	EXPECT_EQ(count(0), 1u);
	parent.deactivate();
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	EXPECT_EQ(count(0), 0u);
	parent.transform().place({10, 0, 0});
	collider.deactivate();
	parent.activate();
	EXPECT_EQ(count(10), 0u);
	collider.activate();
	EXPECT_EQ(count(0), 0u);
	EXPECT_EQ(count(10), 1u);
	child.deactivate();
	EXPECT_EQ(count(10), 0u);
	child.activate();
	EXPECT_EQ(count(10), 1u);
	engine.root().deactivate();
	EXPECT_EQ(count(10), 0u);
	engine.root().activate();
	EXPECT_EQ(count(10), 1u);
}

TEST(ColliderTest, CategoryChangesAndGeometryAreVisibleBeforeEditionNotification)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	engine.addEntity(&entity);
	auto &collider = entity.addComponent<WorldCollider>();
	const auto mask = spk::NamedMaskRegistry::layers().registerName("engine-collider-layer");
	const auto count = [&](float x, const spk::Geometry::BVH::Filter &filter) {
		std::size_t hits = 0;
		spk::services(&engine)->colliders->query({{x, 0, 0}, {x + 1, 1, 1}}, filter, [&](const spk::Collider &) {
			++hits;
			return true;
		});
		return hits;
	};
	const auto reads = collider.reads;
	std::size_t editions = 0;
	auto contract = collider.subscribeToEdition([&](const spk::Collider &) {
		++editions;
		EXPECT_EQ(count(editions == 1 ? 0.0f : 5.0f, {mask, std::nullopt}), 1u);
	});
	entity.addLayer("engine-collider-layer");
	EXPECT_EQ(collider.reads, reads);
	entity.transform().place({5, 0, 0});
	EXPECT_EQ(editions, 2u);
	EXPECT_EQ(count(0, {}), 0u);
}

TEST(ColliderTest, EngineAndOwnerDestructionDetachSurvivingCollider)
{
	WorldCollider collider;
	auto entity = std::make_unique<spk::Entity3D>("entity");
	{
		spk::EngineHeadless engine;
		engine.addEntity(entity.get());
		collider.attach(entity.get());
		EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	}
	EXPECT_EQ(collider.context(), nullptr);
	EXPECT_EQ(collider.owner(), entity.get());
	spk::EngineHeadless second;
	second.addEntity(entity.get());
	EXPECT_EQ(spk::services(&second)->colliders->count(), 1u);
	entity.reset();
	EXPECT_EQ(spk::services(&second)->colliders->count(), 0u);
	EXPECT_EQ(collider.owner(), nullptr);
	EXPECT_EQ(collider.context(), nullptr);
	EXPECT_NO_THROW(collider.setLocalBounds({{1, 1, 1}, {2, 2, 2}}));
}

TEST(ColliderTest, ExternalColliderDestructionAndStandaloneIndexTransfer)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	spk::Geometry::BVH standalone;
	{
		WorldCollider collider;
		collider.attach(&entity);
		standalone.insert(collider);
		engine.addEntity(&entity);
		EXPECT_TRUE(standalone.empty());
		EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	}
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
}

TEST(ColliderTest, RepeatedContextCyclesWithLargePopulation)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D parent("parent");
	constexpr std::size_t count = 512;
	std::vector<std::unique_ptr<spk::Entity3D>> children;
	children.reserve(count);
	for (std::size_t i = 0; i < count; ++i)
	{
		auto child = std::make_unique<spk::Entity3D>("child", &parent);
		child->transform().place({static_cast<float>(2 * i), 0, 0});
		child->addComponent<WorldCollider>();
		children.push_back(std::move(child));
	}
	for (int cycle = 0; cycle < 4; ++cycle)
	{
		first.addEntity(&parent);
		EXPECT_EQ(spk::services(&first)->colliders->count(), count);
		second.addEntity(&parent);
		EXPECT_EQ(spk::services(&first)->colliders->count(), 0u);
		EXPECT_EQ(spk::services(&second)->colliders->count(), count);
		std::size_t hits = 0;
		spk::services(&second)->colliders->query({{0, 0, 0}, {1024, 1, 1}}, [&](const spk::Collider &) {
			++hits;
			return true;
		});
		EXPECT_EQ(hits, count);
		second.removeEntity(&parent);
		EXPECT_EQ(spk::services(&second)->colliders->count(), 0u);
	}
}

TEST(ColliderTest, EngineDestroyedBeforeEntityAndOwnedCollider)
{
	spk::Entity3D entity("entity");
	auto &collider = entity.addComponent<WorldCollider>();
	{
		spk::EngineHeadless engine;
		engine.addEntity(&entity);
		EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	}
	EXPECT_EQ(entity.context(), nullptr);
	EXPECT_EQ(collider.context(), nullptr);
	EXPECT_EQ(collider.owner(), &entity);
	spk::EngineHeadless next;
	next.addEntity(&entity);
	EXPECT_EQ(spk::services(&next)->colliders->count(), 1u);
	entity.removeComponent(collider);
	EXPECT_EQ(spk::services(&next)->colliders->count(), 0u);
}

TEST(ColliderTest, DestroyingParentDetachesSurvivingChildHierarchy)
{
	spk::EngineHeadless engine;
	auto parent = std::make_unique<spk::Entity3D>("parent");
	spk::Entity3D child("child", parent.get());
	auto &collider = child.addComponent<WorldCollider>();
	engine.addEntity(parent.get());
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	parent.reset();
	EXPECT_EQ(child.parent(), nullptr);
	EXPECT_EQ(child.context(), nullptr);
	EXPECT_EQ(collider.context(), nullptr);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
	engine.addEntity(&child);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
}

TEST(ColliderTest, IndependentEnginesContainOnlyTheirOwnColliders)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D left("left");
	spk::Entity3D right("right");
	first.addEntity(&left);
	second.addEntity(&right);
	auto &leftCollider = left.addComponent<WorldCollider>();
	auto &rightCollider = right.addComponent<WorldCollider>();
	const spk::Geometry::AxisAlignedBox bounds{{0, 0, 0}, {1, 1, 1}};
	const auto verify = [&](const spk::EngineHeadless &engine, const spk::Collider &expected) {
		std::size_t hits = 0;
		EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
		EXPECT_TRUE(spk::services(&engine)->colliders->query(bounds, [&](const spk::Collider &candidate) {
			EXPECT_EQ(&candidate, &expected);
			++hits;
			return true;
		}));
		EXPECT_EQ(hits, 1u);
	};
	verify(first, leftCollider);
	verify(second, rightCollider);
}

TEST(ColliderTest, ReparentWithinEngineRefreshesGeometryAndInheritedActivation)
{
	spk::EngineHeadless engine;
	spk::Entity3D first("first");
	spk::Entity3D second("second");
	spk::Entity3D child("child", &first);
	engine.addEntity(&first);
	engine.addEntity(&second);
	second.transform().place({20, 0, 0});
	second.deactivate();
	child.addComponent<WorldCollider>();
	const auto count = [&](float x) {
		std::size_t hits = 0;
		spk::services(&engine)->colliders->query({{x, 0, 0}, {x + 1, 1, 1}}, [&](const spk::Collider &) {
			++hits;
			return true;
		});
		return hits;
	};
	EXPECT_EQ(count(0), 1u);
	child.setParent(second);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	EXPECT_EQ(count(0), 0u);
	EXPECT_EQ(count(20), 0u);
	second.activate();
	EXPECT_EQ(count(20), 1u);
	child.setParent(first);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	EXPECT_EQ(count(0), 1u);
	EXPECT_EQ(count(20), 0u);
}

TEST(ColliderTest, CollectionOwnedColliderCannotBeReattached)
{
	spk::EngineHeadless engine;
	spk::Entity3D first("first");
	spk::Entity3D second("second");
	engine.addEntity(&first);
	engine.addEntity(&second);
	auto &collider = first.addComponent<WorldCollider>();
	EXPECT_THROW(collider.attach(&second), std::logic_error);
	EXPECT_THROW(collider.attach(nullptr), std::logic_error);
	EXPECT_EQ(first.getComponent<spk::Collider>(), &collider);
	EXPECT_EQ(second.getComponent<spk::Collider>(), nullptr);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
}

TEST(ColliderTest, IndependentContextChangeIsRejectedThroughBase)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D entity("entity");
	first.addEntity(&entity);
	auto &collider = entity.addComponent<WorldCollider>();
	auto &contextual = static_cast<spk::ContextualizableTrait<spk::EngineHeadless *> &>(collider);
	EXPECT_THROW(contextual.changeContext(&second), std::logic_error);
	EXPECT_EQ(collider.context(), &first);
	EXPECT_EQ(spk::services(&first)->colliders->count(), 1u);
	EXPECT_EQ(spk::services(&second)->colliders->count(), 0u);
}

TEST(ColliderTest, WrongEngineRemovalDoesNotChangeMembership)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	spk::Entity3D entity("entity");
	first.addEntity(&entity);
	entity.addComponent<WorldCollider>();
	second.removeEntity(&entity);
	EXPECT_EQ(entity.context(), &first);
	EXPECT_EQ(spk::services(&first)->colliders->count(), 1u);
	EXPECT_EQ(spk::services(&second)->colliders->count(), 0u);
}

TEST(ColliderTest, BoundingBoxCacheIsSharedByQueriesAndShapeReads)
{
	WorldCollider collider;
	EXPECT_EQ(collider.reads, 0u);
	EXPECT_EQ(collider.boundingBox(), (spk::Geometry::AxisAlignedBox{{0, 0, 0}, {1, 1, 1}}));
	EXPECT_EQ(collider.reads, 1u);
	spk::Geometry::BVH tree;
	tree.insert(collider);
	EXPECT_EQ(collider.reads, 1u);
	collider.setLocalBounds({{2, 0, 0}, {3, 1, 1}});
	EXPECT_EQ(collider.reads, 2u);
	EXPECT_EQ(collider.boundingBox().minimum.x, 2.0f);
	EXPECT_EQ(collider.reads, 2u);
}

TEST(ColliderTest, ThrowingContextObserverDoesNotInterruptMembership)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	auto failing = entity.subscribeToContextEdition([](spk::EngineHeadless *const &, spk::EngineHeadless *const &) {
		throw std::runtime_error("observer");
	});
	auto &collider = entity.addComponent<WorldCollider>();
	EXPECT_THROW(engine.addEntity(&entity), std::runtime_error);
	EXPECT_EQ(entity.context(), &engine);
	EXPECT_EQ(collider.context(), &engine);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
	failing.resign();
	engine.removeEntity(&entity);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
}

TEST(ColliderTest, ThrowingTransformObserverDoesNotInterruptSiblingOrDescendantUpdates)
{
	spk::EngineHeadless engine;
	spk::Entity3D parent("parent");
	spk::Entity3D child("child", &parent);
	engine.addEntity(&parent);
	auto failing = parent.transform().subscribeToEdition([](const spk::Transform3D &) {
		throw std::runtime_error("observer");
	});
	parent.addComponent<WorldCollider>();
	parent.addComponent<WorldCollider>();
	child.addComponent<WorldCollider>();
	EXPECT_THROW(parent.transform().place({10, 0, 0}), std::runtime_error);
	std::size_t hits = 0;
	spk::services(&engine)->colliders->query({{10, 0, 0}, {11, 1, 1}}, [&](const spk::Collider &) {
		++hits;
		return true;
	});
	EXPECT_EQ(hits, 3u);
}

TEST(ColliderTest, InvalidBoundsLeaveIndexAndValidEditionRestoresMembership)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("entity");
	engine.addEntity(&entity);
	auto &collider = entity.addComponent<WorldCollider>();
	EXPECT_THROW(collider.setLocalBounds({{3, 0, 0}, {1, 1, 1}}), std::invalid_argument);
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 0u);
	EXPECT_EQ(collider.context(), &engine);
	collider.setLocalBounds({{2, 0, 0}, {3, 1, 1}});
	EXPECT_EQ(spk::services(&engine)->colliders->count(), 1u);
}

TEST(ColliderTest, ReciprocalContactsFollowLifecycleAndFilters)
{
	spk::EngineHeadless engine;
	spk::Entity3D left("left");
	spk::Entity3D right("right");
	right.addLayer("contact-target");
	right.transform().place({5, 0, 0});
	auto &a = left.addComponent<WorldCollider>();
	auto &b = right.addComponent<WorldCollider>();
	int enters = 0;
	int exits = 0;
	auto enter = a.OnAABBIntersect().subscribe(spk::Collision::Status::Entry, [&](const spk::AABBHit &hit) {
		EXPECT_EQ(hit.other.collider, &b);
		++enters;
	});
	auto exit = a.OnAABBIntersect().subscribe(spk::Collision::Status::Exit, [&](const spk::AABBHit &) {
		++exits;
	});
	engine.addEntity(&left);
	engine.addEntity(&right);
	right.transform().place({0.5f, 0, 0});
	EXPECT_EQ(enters, 1);
	EXPECT_EQ(a.aabbContactCount(), 1u);
	EXPECT_EQ(b.aabbContactCount(), 1u);
	EXPECT_EQ(a.collisionContactCount(), 0u);
	right.transform().place({0.6f, 0, 0});
	EXPECT_EQ(enters, 1);
	right.deactivate();
	EXPECT_EQ(exits, 1);
	right.activate();
	EXPECT_EQ(enters, 2);
	a.setContactFilter({.layers = spk::NamedMaskRegistry::layers().mask("contact-target")});
	right.removeLayer("contact-target");
	EXPECT_EQ(exits, 2);
	right.addLayer("contact-target");
	EXPECT_EQ(enters, 3);
	engine.removeEntity(&right);
	EXPECT_EQ(exits, 3);
	EXPECT_EQ(a.aabbContactCount(), 0u);
}

TEST(ColliderTest, CollisionTransitionsAreDistinctFromAABBTransitions)
{
	spk::EngineHeadless engine;
	spk::Entity3D left("left");
	spk::Entity3D right("right");
	right.transform().place({3, 0, 0});
	auto &a = left.addComponent<spk::SphereCollider>();
	auto &b = right.addComponent<spk::SphereCollider>();

	struct Events
	{
		int broadEnter = 0;
		int broadExit = 0;
		int exactEnter = 0;
		int exactExit = 0;
	};
	Events leftEvents;
	Events rightEvents;
	std::vector<spk::Collider::ContactContract> contracts;
	const auto subscribe = [&](spk::Collider &self, spk::Collider &other, Events &events) {
		const auto callback = [self = &self, other = &other](int &counter) {
			return [self, other, &counter](const spk::AABBHit &hit) {
				EXPECT_EQ(hit.self.collider, self);
				EXPECT_EQ(hit.other.collider, other);
				++counter;
			};
		};
		contracts.push_back(self.OnAABBIntersect().subscribe(spk::Collision::Status::Entry, callback(events.broadEnter)));
		contracts.push_back(self.OnAABBIntersect().subscribe(spk::Collision::Status::Exit, callback(events.broadExit)));
		contracts.push_back(self.OnPenetration().subscribe(spk::Collision::Status::Entry, callback(events.exactEnter)));
		contracts.push_back(self.OnPenetration().subscribe(spk::Collision::Status::Exit, callback(events.exactExit)));
	};
	subscribe(a, b, leftEvents);
	subscribe(b, a, rightEvents);

	const auto expectEvents = [&](int broadEnter, int broadExit, int exactEnter, int exactExit) {
		for (const auto *events : {&leftEvents, &rightEvents})
		{
			EXPECT_EQ(events->broadEnter, broadEnter);
			EXPECT_EQ(events->broadExit, broadExit);
			EXPECT_EQ(events->exactEnter, exactEnter);
			EXPECT_EQ(events->exactExit, exactExit);
		}
	};

	engine.addEntity(&left);
	engine.addEntity(&right);
	expectEvents(0, 0, 0, 0);

	right.transform().place({0.9f, 0.9f, 0});
	expectEvents(1, 0, 0, 0);
	right.transform().place({0.5f, 0.5f, 0});
	expectEvents(1, 0, 1, 0);
	EXPECT_EQ(a.collisionContactCount(), 1u);
	EXPECT_EQ(b.collisionContactCount(), 1u);
	right.transform().place({0.4f, 0.4f, 0});
	expectEvents(1, 0, 1, 0);
	right.transform().place({0.9f, 0.9f, 0});
	expectEvents(1, 0, 1, 1);
	right.transform().place({3, 0, 0});
	expectEvents(1, 1, 1, 1);
	EXPECT_EQ(a.aabbContactCount(), 0u);
	EXPECT_EQ(b.aabbContactCount(), 0u);
}

TEST(ColliderTest, CallbackMovementQueuesReciprocalExitWithoutRecursion)
{
	spk::EngineHeadless engine;
	spk::Entity3D left("left");
	spk::Entity3D right("right");
	right.transform().place({3, 0, 0});
	auto &a = left.addComponent<WorldCollider>();
	auto &b = right.addComponent<WorldCollider>();
	engine.addEntity(&left);
	engine.addEntity(&right);
	std::vector<int> events;
	auto moving = b.OnAABBIntersect().subscribe(spk::Collision::Status::Entry, [&](const spk::AABBHit &) {
		EXPECT_EQ(a.aabbContactCount(), 1u);
		events.push_back(1);
		right.transform().place({3, 0, 0});
	});
	auto stationary = a.OnAABBIntersect().subscribe(spk::Collision::Status::Entry, [&](const spk::AABBHit &) {
		events.push_back(2);
	});
	auto movingExit = b.OnAABBIntersect().subscribe(spk::Collision::Status::Exit, [&](const spk::AABBHit &) {
		events.push_back(3);
	});
	auto stationaryExit = a.OnAABBIntersect().subscribe(spk::Collision::Status::Exit, [&](const spk::AABBHit &) {
		events.push_back(4);
	});
	right.transform().place({0.5f, 0, 0});
	EXPECT_EQ(events, (std::vector<int>{1, 2, 3, 4}));
	EXPECT_EQ(a.aabbContactCount(), 0u);
	EXPECT_EQ(b.aabbContactCount(), 0u);
}

TEST(ColliderTest, AncestorDeactivationAndDestructionRemoveContacts)
{
	spk::EngineHeadless engine;
	spk::Entity parent("parent");
	spk::Entity3D left("left");
	auto right = std::make_unique<spk::Entity3D>("right");
	right->setParent(parent);
	auto &a = left.addComponent<WorldCollider>();
	right->addComponent<WorldCollider>();
	engine.addEntity(&left);
	engine.addEntity(&parent);
	EXPECT_EQ(a.aabbContactCount(), 1u);
	int exits = 0;
	auto exit = a.OnAABBIntersect().subscribe(spk::Collision::Status::Exit, [&](const spk::AABBHit &) {
		++exits;
	});
	parent.deactivate();
	EXPECT_EQ(exits, 1);
	EXPECT_EQ(a.aabbContactCount(), 0u);
	parent.activate();
	EXPECT_EQ(a.aabbContactCount(), 1u);
	right.reset();
	EXPECT_EQ(exits, 2);
	EXPECT_EQ(a.aabbContactCount(), 0u);
}

TEST(ColliderTest, CollisionChannelsDistinguishContactAndPenetration)
{
	spk::EngineHeadless engine;
	spk::Entity3D left("left"), right("right");
	auto &a = left.addComponent<spk::SphereCollider>();
	auto &b = right.addComponent<spk::SphereCollider>();
	right.transform().place({3, 0, 0});
	using Status = spk::Collision::Status;
	std::vector<int> events;
	auto broadEntry = a.OnAABBIntersect().subscribe(Status::Entry, [&](const spk::CollisionHit &) {
		events.push_back(1);
	});
	auto broadExit = a.OnAABBIntersect().subscribe(Status::Exit, [&](const spk::CollisionHit &) {
		events.push_back(-1);
	});
	auto contactEntry = a.OnContact().subscribe(Status::Entry, [&](const spk::CollisionHit &) {
		events.push_back(2);
	});
	auto contactExit = a.OnContact().subscribe(Status::Exit, [&](const spk::CollisionHit &) {
		events.push_back(-2);
	});
	auto penetrationEntry = a.OnPenetration().subscribe(Status::Entry, [&](const spk::CollisionHit &hit) {
		ASSERT_TRUE(hit.normal && hit.penetrationDepth);
		EXPECT_NEAR(*hit.penetrationDepth, 0.25, 1e-7);
		EXPECT_NEAR(hit.normal->x, -1, 1e-7);
		events.push_back(3);
	});
	auto penetrationExit = a.OnPenetration().subscribe(Status::Exit, [&](const spk::CollisionHit &) {
		events.push_back(-3);
	});
	auto reciprocal = b.OnPenetration().subscribe(Status::Entry, [&](const spk::CollisionHit &hit) {
		ASSERT_TRUE(hit.normal);
		EXPECT_NEAR(hit.normal->x, 1, 1e-7);
	});
	engine.addEntity(&left);
	engine.addEntity(&right);
	right.transform().place({1, 0, 0});
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(a.penetrationCount(), 0u);
	right.transform().place({0.75f, 0, 0});
	EXPECT_EQ(a.contactCount(), 0u);
	EXPECT_EQ(a.penetrationCount(), 1u);
	right.transform().place({1, 0, 0});
	right.transform().place({3, 0, 0});
	EXPECT_EQ(events, (std::vector<int>{1, 2, -2, 3, -3, 2, -2, -1}));
}

TEST(ColliderTest, CollisionChannelsUseEngineContactTolerance)
{
	spk::EngineHeadless engine;
	spk::Entity3D left("left"), right("right");
	auto &a = left.addComponent<spk::SphereCollider>();
	auto &b = right.addComponent<spk::SphereCollider>();
	right.transform().place({3, 0, 0});
	using Status = spk::Collision::Status;
	constexpr float tolerance = spk::EngineHeadless::Constants::CollisionContactTolerance;
	std::vector<int> events;
	auto contactEntry = a.OnContact().subscribe(Status::Entry, [&](const spk::CollisionHit &hit) {
		ASSERT_TRUE(hit.penetrationDepth);
		EXPECT_LE(*hit.penetrationDepth, tolerance);
		events.push_back(1);
	});
	auto contactExit = a.OnContact().subscribe(Status::Exit, [&](const spk::CollisionHit &) {
		events.push_back(-1);
	});
	auto penetrationEntry = a.OnPenetration().subscribe(Status::Entry, [&](const spk::CollisionHit &hit) {
		ASSERT_TRUE(hit.penetrationDepth);
		EXPECT_GT(*hit.penetrationDepth, tolerance);
		events.push_back(2);
	});
	auto penetrationExit = a.OnPenetration().subscribe(Status::Exit, [&](const spk::CollisionHit &) {
		events.push_back(-2);
	});
	engine.addEntity(&left);
	engine.addEntity(&right);
	right.transform().place({1, 0, 0});
	right.transform().place({1 - tolerance * 0.5f, 0, 0});
	EXPECT_EQ(a.contactCount(), 1u);
	EXPECT_EQ(b.contactCount(), 1u);
	EXPECT_EQ(a.penetrationCount(), 0u);
	EXPECT_EQ(events, (std::vector<int>{1}));
	right.transform().place({1 - tolerance * 2, 0, 0});
	EXPECT_EQ(a.contactCount(), 0u);
	EXPECT_EQ(b.contactCount(), 0u);
	EXPECT_EQ(a.penetrationCount(), 1u);
	EXPECT_EQ(b.penetrationCount(), 1u);
	EXPECT_EQ(events, (std::vector<int>{1, -1, 2}));
	right.transform().place({1 - tolerance * 0.5f, 0, 0});
	right.transform().place({3, 0, 0});
	EXPECT_EQ(events, (std::vector<int>{1, -1, 2, -2, 1, -1}));
}
