#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "core/container/named_mask.hpp"
#include "engine/ecs/entity.hpp"

TEST(NamedMaskRegistryTest, SingleAndMultipleNamesShareTheSameMapping)
{
	spk::NamedMaskRegistry registry;
	const auto first = registry.registerName("first");
	const auto second = registry.registerName("second");
	EXPECT_EQ(first.count(), 1u);
	EXPECT_EQ(second.count(), 1u);
	EXPECT_TRUE((first & second).none());
	EXPECT_EQ(registry.mask(std::vector<std::string>{"first", "second", "first"}), first | second);
	EXPECT_TRUE(registry.mask(std::vector<std::string>{}).none());
	EXPECT_EQ(registry.registerName("first"), first);
}

TEST(NamedMaskRegistryTest, IndependentRegistriesMayReuseTheSameBits)
{
	spk::NamedMaskRegistry layers;
	spk::NamedMaskRegistry tags;
	EXPECT_EQ(layers.registerName("terrain"), tags.registerName("enemy"));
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
	EXPECT_EQ(entity.layers(), (spk::Entity::CategoryNames{"category-test-actor", "category-test-world"}));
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

TEST(NamedMaskRegistryTest, UnknownLookupsDoNotConsumeCapacity)
{
	spk::NamedMaskRegistry registry;
	for (int i = 0; i < 256; ++i)
	{
		EXPECT_TRUE(registry.mask(std::to_string(i)).none());
	}
	EXPECT_FALSE(registry.contains("missing"));
	const auto known = registry.registerName("known");
	EXPECT_EQ(registry.mask(std::vector<std::string>{"missing", "known"}), known);
	EXPECT_TRUE(registry.contains("known"));
}

TEST(EntityCategoryTest, BulkEditsUseCanonicalSetSemantics)
{
	spk::Entity entity("entity");
	int editions = 0;
	auto contract = entity.subscribeToCategoryEdition([&](const spk::Entity &) {
		++editions;
	});
	entity.setLayers({"set-z", "set-a", "set-z"});
	entity.setLayers({"set-a", "set-z"});
	entity.addLayer("set-z");
	EXPECT_EQ(entity.layers(), (spk::Entity::CategoryNames{"set-a", "set-z"}));
	EXPECT_EQ(entity.layerMask().count(), 2u);
	entity.setTags({"set-z", "set-a", "set-a"});
	entity.setTags({"set-a", "set-z"});
	EXPECT_EQ(entity.tags(), (spk::Entity::CategoryNames{"set-a", "set-z"}));
	EXPECT_EQ(editions, 2);
}
