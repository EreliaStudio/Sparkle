#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <type_traits>

#include "collision/collider.hpp"
#include "design_pattern/trait/updatable_trait.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"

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

		[[nodiscard]] const spk::Geometry::AxisAlignedBox &boundingBox() const override
		{
			return _bounds;
		}

		void edit()
		{
			_notifyEdition();
		}
	};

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
