#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "container/named_mask.hpp"
#include "engine/entity.hpp"

TEST(NamedMaskRegistryTest, SingleAndMultipleNamesShareTheSameMapping)
{
	spk::NamedMaskRegistry registry;
	const auto first = registry.mask("first");
	const auto second = registry.mask("second");
	EXPECT_EQ(first.count(), 1u);
	EXPECT_EQ(second.count(), 1u);
	EXPECT_TRUE((first & second).none());
	EXPECT_EQ(registry.mask(std::vector<std::string>{"first", "second", "first"}), first | second);
	EXPECT_TRUE(registry.mask(std::vector<std::string>{}).none());
	EXPECT_EQ(registry.mask("first"), first);
}

TEST(NamedMaskRegistryTest, IndependentRegistriesMayReuseTheSameBits)
{
	spk::NamedMaskRegistry layers;
	spk::NamedMaskRegistry tags;
	EXPECT_EQ(layers.mask("terrain"), tags.mask("enemy"));
	EXPECT_NE(&spk::NamedMaskRegistry::layers(), &spk::NamedMaskRegistry::tags());
}

TEST(EntityCategoryTest, IndividualEditsUpdateNamesAndMasks)
{
	spk::Entity entity("entity");
	EXPECT_TRUE(entity.layerMask().none());
	EXPECT_TRUE(entity.tagMask().none());
	entity.addLayer("category-test-world");
	entity.addLayer("category-test-actor");
	entity.addTag("category-test-world");
	EXPECT_TRUE(entity.hasLayer("category-test-world"));
	EXPECT_TRUE(entity.hasTag("category-test-world"));
	EXPECT_FALSE(entity.hasTag("category-test-actor"));
	EXPECT_EQ(entity.layers(), (spk::Entity::CategoryNames{"category-test-world", "category-test-actor"}));
	EXPECT_EQ(entity.tags(), (spk::Entity::CategoryNames{"category-test-world"}));
	EXPECT_EQ(entity.layerMask(), spk::NamedMaskRegistry::layers().mask(entity.layers()));
	EXPECT_EQ(entity.tagMask(), spk::NamedMaskRegistry::tags().mask(entity.tags()));
	entity.removeLayer("category-test-world");
	EXPECT_FALSE(entity.hasLayer("category-test-world"));
	EXPECT_TRUE(entity.hasTag("category-test-world"));
	EXPECT_EQ(entity.layerMask().count(), 1u);
	entity.removeTag("category-test-world");
	EXPECT_TRUE(entity.tags().empty());
	EXPECT_TRUE(entity.tagMask().none());
	entity.removeLayer(entity.layers().front());
	EXPECT_TRUE(entity.layerMask().none());
}

TEST(EntityCategoryTest, NotificationsOnlyFollowActualIndividualChanges)
{
	spk::Entity entity("entity");
	int notifications = 0;
	auto contract = entity.subscribeToCategoryEdition([&](const spk::Entity &source) {
		++notifications;
		EXPECT_EQ(&source, &entity);
		EXPECT_EQ(source.layerMask(), spk::NamedMaskRegistry::layers().mask(source.layers()));
		EXPECT_EQ(source.tagMask(), spk::NamedMaskRegistry::tags().mask(source.tags()));
	});
	entity.removeLayer("category-test-absent");
	entity.removeTag("category-test-absent");
	EXPECT_EQ(notifications, 0);
	entity.addLayer("category-test-world");
	entity.addLayer("category-test-world");
	entity.addTag("category-test-world");
	entity.addTag("category-test-world");
	EXPECT_EQ(notifications, 2);
	entity.removeLayer("category-test-world");
	entity.removeLayer("category-test-world");
	entity.removeTag("category-test-world");
	entity.removeTag("category-test-world");
	EXPECT_EQ(notifications, 4);
	EXPECT_TRUE(contract.isValid());
}

TEST(EntityCategoryTest, SharedNamesHaveStableMasksAcrossEntities)
{
	spk::Entity first("first");
	spk::Entity second("second");
	first.addLayer("category-test-shared");
	second.addLayer("category-test-shared");
	first.addTag("category-test-shared");
	second.addTag("category-test-shared");
	EXPECT_EQ(first.layerMask(), second.layerMask());
	EXPECT_EQ(first.tagMask(), second.tagMask());
	first.removeLayer("category-test-shared");
	first.removeTag("category-test-shared");
	EXPECT_TRUE(second.hasLayer("category-test-shared"));
	EXPECT_TRUE(second.hasTag("category-test-shared"));
}
