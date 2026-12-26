#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "core/geometry/bvh.hpp"

namespace
{
	using Box = spk::Geometry::AxisAlignedBox;
	using Tree = spk::Geometry::BVH::Instance;

	class TestLeaf final : public Tree::Leaf
	{
	protected:
		[[nodiscard]] spk::CategoryMask getLayerMask() const noexcept override
		{
			++layerReads;
			return sourceLayers;
		}

		[[nodiscard]] spk::CategoryMask getTagMask() const noexcept override
		{
			++tagReads;
			return sourceTags;
		}

	public:
		spk::CategoryMask sourceLayers;
		spk::CategoryMask sourceTags;
		mutable std::size_t layerReads = 0;
		mutable std::size_t tagReads = 0;

		void editCategories(spk::CategoryMask layers, spk::CategoryMask tags)
		{
			sourceLayers = layers;
			sourceTags = tags;
			refreshCategoryMasks();
		}

		void editBounds(const Box &next)
		{
			bounds = next;
			refreshBoundingBox();
		}

		Box bounds;
		int value;
		mutable std::size_t reads = 0;
		bool fail = false;

		TestLeaf(const Box &bounds, int value) :
			bounds(bounds),
			value(value)
		{
		}

		[[nodiscard]] const Box &boundingBox() const override
		{
			++reads;
			if (fail)
			{
				throw std::runtime_error("bounding box unavailable");
			}
			return bounds;
		}
	};

	static_assert(std::is_abstract_v<Tree::Object>);
	static_assert(std::is_abstract_v<Tree::Leaf>);
	static_assert(std::is_base_of_v<Tree::Object, Tree::Leaf>);
	static_assert(!std::is_copy_constructible_v<TestLeaf>);
	static_assert(!std::is_move_constructible_v<TestLeaf>);

	Box at(float x, float y = 0, float z = 0)
	{
		return {{x, y, z}, {x + 1, y + 1, z + 1}};
	}

	std::set<int> collect(const Tree &tree, const Box &bounds)
	{
		std::set<int> result;
		EXPECT_TRUE(tree.query(bounds, [&](const Tree::Leaf &leaf) {
			EXPECT_TRUE(result.insert(static_cast<const TestLeaf &>(leaf).value).second);
			return true;
		}));
		return result;
	}
}

TEST(BVHTest, EmptyTreeDoesNotVisitAnything)
{
	Tree tree;
	TestLeaf leaf(at(0), 1);
	EXPECT_TRUE(tree.empty());
	EXPECT_EQ(tree.size(), 0u);
	EXPECT_EQ(tree.height(), 0u);
	EXPECT_FALSE(tree.contains(leaf));
	EXPECT_TRUE(collect(tree, at(0)).empty());
}

TEST(BVHTest, SingleLeafSupportsQueriesAndRemoval)
{
	Tree tree;
	TestLeaf leaf(at(0), 42);
	tree.insert(leaf);
	EXPECT_TRUE(tree.contains(leaf));
	EXPECT_EQ(tree.size(), 1u);
	EXPECT_EQ(tree.height(), 0u);
	EXPECT_EQ(collect(tree, at(0)), (std::set<int>{42}));
	EXPECT_TRUE(collect(tree, at(3)).empty());
	tree.remove(leaf);
	EXPECT_TRUE(tree.empty());
	EXPECT_FALSE(tree.contains(leaf));
	EXPECT_TRUE(collect(tree, at(0)).empty());
}

TEST(BVHTest, ClosedOverlapIncludesTouchingLeaves)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(2), 2);
	tree.insert(first);
	tree.insert(second);
	EXPECT_EQ(collect(tree, at(1)), (std::set<int>{1, 2}));
}

TEST(BVHTest, UpdatePreservesLeafIdentityAndMembership)
{
	Tree tree;
	TestLeaf moved(at(0), 1);
	TestLeaf other(at(5), 2);
	tree.insert(moved);
	tree.insert(other);
	moved.bounds = at(10);
	tree.update(moved);
	EXPECT_TRUE(tree.contains(moved));
	EXPECT_TRUE(tree.contains(other));
	EXPECT_TRUE(collect(tree, at(0)).empty());
	EXPECT_EQ(collect(tree, at(10)), (std::set<int>{1}));
	EXPECT_EQ(collect(tree, at(5)), (std::set<int>{2}));
	tree.update(moved);
	EXPECT_EQ(tree.size(), 2u);
	EXPECT_EQ(other.reads, 1u);
}

TEST(BVHTest, ContainedEditsRefitExactBoundsWithoutResamplingNeighbours)
{
	Tree tree;
	TestLeaf enclosure({{0, 0, 0}, {8, 8, 8}}, 1);
	TestLeaf moving(at(1, 1, 1), 2);
	TestLeaf distant(at(100), 3);
	tree.insert(enclosure);
	tree.insert(moving);
	tree.insert(distant);
	for (int i = 0; i < 6; ++i)
	{
		const float x = static_cast<float>(i + 1);
		moving.editBounds(at(x, 1, 1));
		const Box oldPoint{{0.5f, 1.5f, 1.5f}, {0.5f, 1.5f, 1.5f}};
		const Box newPoint{{x + 0.5f, 1.5f, 1.5f}, {x + 0.5f, 1.5f, 1.5f}};
		EXPECT_EQ(collect(tree, oldPoint), (std::set<int>{1}));
		EXPECT_EQ(collect(tree, newPoint), (std::set<int>{1, 2}));
	}
	moving.editBounds(at(20));
	EXPECT_EQ(collect(tree, at(20)), (std::set<int>{2}));
	EXPECT_EQ(collect(tree, at(1, 1, 1)), (std::set<int>{1}));
	EXPECT_EQ(enclosure.reads, 1u);
	EXPECT_EQ(distant.reads, 1u);
	EXPECT_EQ(tree.size(), 3u);
}

TEST(BVHTest, SingleLeafUpdateKeepsMembership)
{
	Tree tree;
	TestLeaf leaf(at(0), 1);
	tree.insert(leaf);
	leaf.bounds = at(-10);
	tree.update(leaf);
	EXPECT_TRUE(tree.contains(leaf));
	EXPECT_TRUE(collect(tree, at(0)).empty());
	EXPECT_EQ(collect(tree, at(-10)), (std::set<int>{1}));
}

TEST(BVHTest, RejectsDuplicateAndForeignMembership)
{
	Tree first;
	Tree second;
	TestLeaf leaf(at(0), 1);
	EXPECT_THROW(first.remove(leaf), std::invalid_argument);
	EXPECT_THROW(first.update(leaf), std::invalid_argument);
	first.insert(leaf);
	EXPECT_THROW(first.insert(leaf), std::invalid_argument);
	EXPECT_THROW(second.insert(leaf), std::invalid_argument);
	EXPECT_THROW(second.remove(leaf), std::invalid_argument);
	EXPECT_THROW(second.update(leaf), std::invalid_argument);
	EXPECT_TRUE(first.contains(leaf));
	EXPECT_FALSE(second.contains(leaf));
	EXPECT_TRUE(second.empty());
	first.remove(leaf);
	second.insert(leaf);
	EXPECT_FALSE(first.contains(leaf));
	EXPECT_TRUE(second.contains(leaf));
}

TEST(BVHTest, InvalidBoundsDoNotMutateTree)
{
	Tree tree;
	TestLeaf valid(at(0), 1);
	const Box inverted{{1, 0, 0}, {0, 1, 1}};
	TestLeaf invalid(inverted, 2);
	TestLeaf nonFinite({{0, 0, 0}, {(std::numeric_limits<float>::infinity)(), 1, 1}}, 3);
	tree.insert(valid);
	EXPECT_THROW(tree.insert(invalid), std::invalid_argument);
	EXPECT_THROW(tree.insert(nonFinite), std::invalid_argument);
	valid.bounds = inverted;
	EXPECT_THROW(tree.update(valid), std::invalid_argument);
	const auto visitor = [](const Tree::Leaf &) {
		return true;
	};
	EXPECT_THROW(tree.query(inverted, visitor), std::invalid_argument);
	EXPECT_EQ(tree.size(), 1u);
	EXPECT_EQ(collect(tree, at(0)), (std::set<int>{1}));
	EXPECT_FALSE(tree.contains(invalid));
}

TEST(BVHTest, ThrowingBoundingBoxPreservesPreviousMembership)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(5), 2);
	tree.insert(first);
	second.fail = true;
	EXPECT_THROW(tree.insert(second), std::runtime_error);
	EXPECT_FALSE(tree.contains(second));
	first.fail = true;
	EXPECT_THROW(tree.update(first), std::runtime_error);
	EXPECT_TRUE(tree.contains(first));
	EXPECT_EQ(collect(tree, at(0)), (std::set<int>{1}));
	EXPECT_NO_THROW(tree.remove(first));
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, VisitorCanStopAfterFirstCandidate)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(0), 2);
	tree.insert(first);
	tree.insert(second);
	int calls = 0;
	EXPECT_FALSE(tree.query(at(0), [&](const Tree::Leaf &) {
		++calls;
		return false;
	}));
	EXPECT_EQ(calls, 1);
	EXPECT_EQ(collect(tree, at(0)), (std::set<int>{1, 2}));
}

TEST(BVHTest, QueryReturnsOriginalLeafObjects)
{
	Tree tree;
	TestLeaf first(at(0), 7);
	TestLeaf second(at(0), 7);
	tree.insert(first);
	tree.insert(second);
	std::set<const Tree::Leaf *> actual;
	EXPECT_TRUE(tree.query(at(0), [&](const Tree::Leaf &leaf) {
		actual.insert(&leaf);
		return true;
	}));
	EXPECT_EQ(actual, (std::set<const Tree::Leaf *>{&first, &second}));
}

TEST(BVHTest, LeafBoundsAreSampledOnlyOnInsertAndUpdate)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(5), 2);
	tree.insert(first);
	tree.insert(second);
	EXPECT_EQ(first.reads, 1u);
	EXPECT_EQ(second.reads, 1u);
	first.bounds = at(10);
	EXPECT_EQ(collect(tree, at(0)), (std::set<int>{1}));
	EXPECT_TRUE(collect(tree, at(10)).empty());
	EXPECT_EQ(first.reads, 1u);
	tree.update(first);
	EXPECT_EQ(first.reads, 2u);
	EXPECT_EQ(second.reads, 1u);
	EXPECT_EQ(collect(tree, at(10)), (std::set<int>{1}));
}

TEST(BVHTest, LeafDestructionAutomaticallyRemovesMembership)
{
	Tree tree;
	TestLeaf survivor(at(10), 2);
	tree.insert(survivor);
	{
		TestLeaf temporary(at(0), 1);
		tree.insert(temporary);
		EXPECT_EQ(tree.size(), 2u);
		temporary.fail = true;
	}
	EXPECT_EQ(tree.size(), 1u);
	EXPECT_TRUE(collect(tree, at(0)).empty());
	EXPECT_EQ(collect(tree, at(10)), (std::set<int>{2}));
}

TEST(BVHTest, DestructionOfOnlyLeafEmptiesTree)
{
	Tree tree;
	{
		TestLeaf temporary(at(0), 1);
		tree.insert(temporary);
	}
	EXPECT_TRUE(tree.empty());
	EXPECT_TRUE(collect(tree, at(0)).empty());
}

TEST(BVHTest, TreeDestructionReleasesSurvivingLeaves)
{
	TestLeaf first(at(0), 1);
	TestLeaf second(at(5), 2);
	{
		Tree tree;
		tree.insert(first);
		tree.insert(second);
		first.fail = true;
		second.fail = true;
	}
	first.fail = false;
	second.fail = false;
	Tree replacement;
	EXPECT_NO_THROW(replacement.insert(first));
	EXPECT_NO_THROW(replacement.insert(second));
	EXPECT_EQ(collect(replacement, at(0)), (std::set<int>{1}));
	EXPECT_EQ(collect(replacement, at(5)), (std::set<int>{2}));
}

TEST(BVHTest, OrderedInsertionRemainsBalancedAndLeavesStayValid)
{
	Tree tree;
	std::vector<std::unique_ptr<TestLeaf>> leaves;
	constexpr int count = 2048;
	for (int i = 0; i < count; ++i)
	{
		leaves.push_back(std::make_unique<TestLeaf>(at(static_cast<float>(i * 3)), i));
		tree.insert(*leaves.back());
	}
	EXPECT_LE(tree.height(), 2u * static_cast<std::size_t>(std::ceil(std::log2(count))));
	for (int i = 0; i < count; ++i)
	{
		ASSERT_TRUE(tree.contains(*leaves[i]));
		EXPECT_EQ(collect(tree, at(static_cast<float>(i * 3))), (std::set<int>{i}));
		EXPECT_EQ(leaves[i]->reads, 1u);
	}
	for (int i = 0; i < count; i += 2)
	{
		tree.remove(*leaves[i]);
	}
	EXPECT_EQ(tree.size(), static_cast<std::size_t>(count / 2));
	for (int i = 1; i < count; i += 2)
	{
		EXPECT_TRUE(tree.contains(*leaves[i]));
		tree.remove(*leaves[i]);
	}
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, IdenticalBoundsDoNotDegenerateIntoAChain)
{
	Tree tree;
	std::vector<std::unique_ptr<TestLeaf>> leaves;
	for (int i = 0; i < 1024; ++i)
	{
		leaves.push_back(std::make_unique<TestLeaf>(at(0), i));
		tree.insert(*leaves.back());
	}
	EXPECT_LE(tree.height(), 20u);
	EXPECT_EQ(collect(tree, at(0)).size(), 1024u);
	leaves.clear();
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, SeededMixedOperationsMatchBruteForce)
{
	Tree tree;
	std::vector<std::unique_ptr<TestLeaf>> leaves;
	std::mt19937 random(0xB12345u);
	std::uniform_int_distribution<int> coordinates(-100, 100);
	auto randomBox = [&]() {
		return at(static_cast<float>(coordinates(random)), static_cast<float>(coordinates(random)), static_cast<float>(coordinates(random)));
	};
	int nextValue = 0;
	for (int step = 0; step < 3000; ++step)
	{
		const auto operation = random() % 3;
		if (leaves.empty() || operation == 0)
		{
			leaves.push_back(std::make_unique<TestLeaf>(randomBox(), nextValue++));
			tree.insert(*leaves.back());
		}
		else
		{
			const auto index = random() % leaves.size();
			TestLeaf &leaf = *leaves[index];
			if (operation == 1)
			{
				leaf.bounds = randomBox();
				tree.update(leaf);
				ASSERT_TRUE(tree.contains(leaf));
			}
			else
			{
				tree.remove(leaf);
				EXPECT_FALSE(tree.contains(leaf));
				if (index != leaves.size() - 1)
				{
					leaves[index] = std::move(leaves.back());
				}
				leaves.pop_back();
			}
		}

		EXPECT_EQ(tree.size(), leaves.size());
		const Box query = randomBox().merged(randomBox());
		std::set<int> expected;
		for (const auto &leaf : leaves)
		{
			ASSERT_TRUE(tree.contains(*leaf));
			if (query.overlaps(leaf->bounds))
			{
				expected.insert(leaf->value);
			}
		}
		EXPECT_EQ(collect(tree, query), expected);
	}
	leaves.clear();
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, FilterMatchesBothCategoriesOnSameLeafAndRefitsOnEdition)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(0), 2);
	const spk::CategoryMask layer = spk::CategoryMask{}.set(127);
	const spk::CategoryMask tag = spk::CategoryMask{}.set(64);
	first.editCategories(layer, {});
	second.editCategories({}, tag);
	tree.insert(first);
	tree.insert(second);
	auto count = [&](const Tree::Filter &filter) {
		int result = 0;
		EXPECT_TRUE(tree.query(at(0), filter, [&](const Tree::Leaf &) {
			++result;
			return true;
		}));
		return result;
	};
	EXPECT_EQ(count({layer, std::nullopt}), 1);
	EXPECT_EQ(count({std::nullopt, tag}), 1);
	EXPECT_EQ(count({layer, tag}), 0);
	EXPECT_EQ(count({spk::CategoryMask{}, std::nullopt}), 0);
	first.editCategories(layer, tag);
	EXPECT_EQ(count({layer, tag}), 1);
	EXPECT_EQ(first.reads, 1u);
	first.editCategories({}, {});
	EXPECT_EQ(count({layer, tag}), 0);
	tree.remove(second);
	EXPECT_EQ(count({std::nullopt, tag}), 0);
	EXPECT_EQ(count({}), 1);
}

TEST(BVHTest, NamedMasksAllocateUniqueBitsAndRejectOverflow)
{
	spk::NamedMaskRegistry registry;
	spk::CategoryMask combined;
	for (int i = 0; i < 128; ++i)
	{
		const std::vector<std::string> names{std::to_string(i)};
		const auto mask = registry.registerNames(names);
		EXPECT_EQ(mask.count(), 1u);
		EXPECT_TRUE((combined & mask).none());
		EXPECT_EQ(registry.mask(names), mask);
		combined |= mask;
	}
	EXPECT_TRUE(combined.all());
	EXPECT_TRUE(registry.mask("overflow").none());
	EXPECT_THROW((void)registry.registerName("overflow"), std::length_error);
}

namespace
{
	using Mask = spk::CategoryMask;

	Mask category(std::size_t index)
	{
		return Mask{}.set(index);
	}

	std::set<int> collectFiltered(const Tree &tree, const Box &bounds, const Tree::Filter &filter)
	{
		std::set<int> result;
		EXPECT_TRUE(tree.query(bounds, filter, [&](const Tree::Leaf &leaf) {
			EXPECT_TRUE(result.insert(static_cast<const TestLeaf &>(leaf).value).second);
			return true;
		}));
		return result;
	}
}

TEST(BVHTest, AbsentFiltersIncludeUncategorizedLeavesButEmptyFiltersMatchNothing)
{
	Tree tree;
	TestLeaf unclassified(at(0), 1);
	TestLeaf layered(at(0), 2);
	TestLeaf tagged(at(0), 3);
	TestLeaf both(at(0), 4);
	TestLeaf distant(at(10), 5);
	const auto layer = category(0);
	const auto tag = category(127);
	layered.editCategories(layer, {});
	tagged.editCategories({}, tag);
	both.editCategories(layer, tag);
	distant.editCategories(layer, tag);
	for (auto *leaf : {&unclassified, &layered, &tagged, &both, &distant})
	{
		tree.insert(*leaf);
	}
	const auto bounds = at(0);
	const std::set<int> all{1, 2, 3, 4};
	EXPECT_EQ(collect(tree, bounds), all);
	EXPECT_EQ(collectFiltered(tree, bounds, {}), all);
	EXPECT_EQ(collectFiltered(tree, bounds, {std::nullopt, std::nullopt}), all);
	EXPECT_EQ(collectFiltered(tree, bounds, {layer, std::nullopt}), (std::set<int>{2, 4}));
	EXPECT_EQ(collectFiltered(tree, bounds, {std::nullopt, tag}), (std::set<int>{3, 4}));
	EXPECT_EQ(collectFiltered(tree, bounds, {layer, tag}), (std::set<int>{4}));
	EXPECT_TRUE(collectFiltered(tree, bounds, {Mask{}, std::nullopt}).empty());
	EXPECT_TRUE(collectFiltered(tree, bounds, {std::nullopt, Mask{}}).empty());
	EXPECT_TRUE(collectFiltered(tree, bounds, {Mask{}, Mask{}}).empty());
	EXPECT_TRUE(collectFiltered(tree, bounds, {layer, Mask{}}).empty());
	EXPECT_TRUE(collectFiltered(tree, bounds, {Mask{}, tag}).empty());
}

TEST(BVHTest, MultipleBitsUseAnyMatchWithinEachDimension)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(0), 2);
	TestLeaf third(at(0), 3);
	const auto low = category(0);
	const auto middle = category(63) | category(64);
	const auto high = category(127);
	first.editCategories(low | high, middle);
	second.editCategories(middle, high);
	third.editCategories(high, low);
	tree.insert(first);
	tree.insert(second);
	tree.insert(third);
	EXPECT_EQ(collectFiltered(tree, at(0), {low | middle, middle | high}), (std::set<int>{1, 2}));
	EXPECT_EQ(collectFiltered(tree, at(0), {high, low}), (std::set<int>{3}));
	EXPECT_EQ(collectFiltered(tree, at(0), {Mask{}.set(), Mask{}.set()}), (std::set<int>{1, 2, 3}));
	EXPECT_TRUE(collectFiltered(tree, at(0), {category(126), std::nullopt}).empty());
}

TEST(BVHTest, DeepTreePropagatesCategoryEditsWithoutReadingGeometry)
{
	Tree tree;
	std::vector<std::unique_ptr<TestLeaf>> leaves;
	const auto layer = category(127);
	const auto tag = category(64);
	const Box bounds{{-1, -1, -1}, {1024, 2, 2}};
	for (int i = 0; i < 256; ++i)
	{
		leaves.push_back(std::make_unique<TestLeaf>(at(static_cast<float>(i * 3)), i));
		tree.insert(*leaves.back());
	}
	ASSERT_GT(tree.height(), 1u);
	const auto height = tree.height();
	leaves[7]->editCategories(layer, tag);
	leaves[220]->editCategories(layer, tag);
	EXPECT_EQ(collectFiltered(tree, bounds, {layer, tag}), (std::set<int>{7, 220}));
	leaves[7]->editCategories({}, {});
	EXPECT_EQ(collectFiltered(tree, bounds, {layer, tag}), (std::set<int>{220}));
	leaves[220]->editCategories(layer, {});
	EXPECT_TRUE(collectFiltered(tree, bounds, {layer, tag}).empty());
	EXPECT_EQ(collectFiltered(tree, bounds, {layer, std::nullopt}), (std::set<int>{220}));
	leaves[220]->editCategories({}, {});
	EXPECT_TRUE(collectFiltered(tree, bounds, {layer, std::nullopt}).empty());
	EXPECT_EQ(tree.height(), height);
	EXPECT_EQ(tree.size(), leaves.size());
	for (const auto &leaf : leaves)
	{
		EXPECT_EQ(leaf->reads, 1u);
	}
}

TEST(BVHTest, CategoryMasksSurviveOrderedInsertionsRotationsAndMoves)
{
	Tree tree;
	std::vector<std::unique_ptr<TestLeaf>> leaves;
	const auto layer = category(63);
	const auto tag = category(64);
	const Box bounds{{-10000, -1, -1}, {10000, 2, 2}};
	std::set<int> expected;
	for (int i = 0; i < 256; ++i)
	{
		leaves.push_back(std::make_unique<TestLeaf>(at(static_cast<float>(i * 3)), i));
		if (i % 3 == 0)
		{
			leaves.back()->editCategories(layer, tag);
			expected.insert(i);
		}
		tree.insert(*leaves.back());
		EXPECT_EQ(collectFiltered(tree, bounds, {layer, tag}), expected);
	}
	for (int i = 0; i < 256; ++i)
	{
		leaves[i]->bounds = at(static_cast<float>(-3 * (i + 1)));
		tree.update(*leaves[i]);
		EXPECT_EQ(collectFiltered(tree, bounds, {layer, tag}), expected);
		if (i % 3 == 0)
		{
			EXPECT_EQ(collectFiltered(tree, leaves[i]->bounds, {layer, tag}), (std::set<int>{i}));
		}
	}
	for (int i = 0; i < 256; ++i)
	{
		tree.remove(*leaves[i]);
		expected.erase(i);
		EXPECT_EQ(collectFiltered(tree, bounds, {layer, tag}), expected);
	}
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, RemovingAndDestroyingLeavesClearsMasksAndRecycledBranches)
{
	Tree tree;
	TestLeaf survivor(at(0), 1);
	TestLeaf replacement(at(0), 4);
	const auto layer = category(127);
	const auto tag = category(0);
	survivor.editCategories(layer, {});
	tree.insert(survivor);
	{
		TestLeaf temporary(at(0), 2);
		TestLeaf other(at(0), 3);
		temporary.editCategories(layer, tag);
		other.editCategories(layer, tag);
		tree.insert(temporary);
		tree.insert(other);
		EXPECT_EQ(collectFiltered(tree, at(0), {layer, tag}), (std::set<int>{2, 3}));
		tree.remove(other);
		EXPECT_EQ(collectFiltered(tree, at(0), {layer, tag}), (std::set<int>{2}));
	}
	EXPECT_TRUE(collectFiltered(tree, at(0), {layer, tag}).empty());
	EXPECT_EQ(collectFiltered(tree, at(0), {layer, std::nullopt}), (std::set<int>{1}));
	replacement.editCategories({}, tag);
	tree.insert(replacement);
	EXPECT_TRUE(collectFiltered(tree, at(0), {layer, tag}).empty());
	EXPECT_EQ(collectFiltered(tree, at(0), {std::nullopt, tag}), (std::set<int>{4}));
	tree.remove(survivor);
	tree.remove(replacement);
	tree.insert(replacement);
	EXPECT_EQ(collectFiltered(tree, at(0), {std::nullopt, tag}), (std::set<int>{4}));
}

TEST(BVHTest, DetachedLeafCanChangeCategoriesAndJoinAnotherTree)
{
	Tree first;
	Tree second;
	TestLeaf leaf(at(0), 1);
	const auto oldMask = category(1);
	const auto newMask = category(127);
	leaf.editCategories(oldMask, oldMask);
	first.insert(leaf);
	first.remove(leaf);
	leaf.editCategories(newMask, newMask);
	second.insert(leaf);
	EXPECT_TRUE(collectFiltered(first, at(0), {newMask, newMask}).empty());
	EXPECT_TRUE(collectFiltered(second, at(0), {oldMask, oldMask}).empty());
	EXPECT_EQ(collectFiltered(second, at(0), {newMask, newMask}), (std::set<int>{1}));
}

TEST(BVHTest, FilteredVisitorCanStopOrThrowWithoutChangingMembership)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(0), 2);
	const auto layer = category(127);
	first.editCategories(layer, {});
	second.editCategories(layer, {});
	tree.insert(first);
	tree.insert(second);
	const Tree::Filter filter{layer, std::nullopt};
	int calls = 0;
	EXPECT_FALSE(tree.query(at(0), filter, [&](const Tree::Leaf &) {
		++calls;
		return false;
	}));
	EXPECT_EQ(calls, 1);
	const auto throwingVisitor = [](const Tree::Leaf &) -> bool {
		throw std::runtime_error("visitor failure");
	};
	EXPECT_THROW(tree.query(at(0), filter, throwingVisitor), std::runtime_error);
	EXPECT_EQ(tree.size(), 2u);
	EXPECT_EQ(collectFiltered(tree, at(0), filter), (std::set<int>{1, 2}));
}

TEST(BVHTest, RandomizedSpatialAndCategoryMutationsMatchBruteForce)
{
	struct Entry
	{
		std::unique_ptr<TestLeaf> leaf;
		Mask layers;
		Mask tags;
	};

	for (const auto seed : {0xB12345u, 0xC0FFEEu, 0xDEADBEEFu})
	{
		Tree tree;
		std::vector<Entry> entries;
		std::mt19937 random(seed);
		std::uniform_int_distribution<int> coordinates(-32, 32);
		auto randomBox = [&]() {
			const float x = static_cast<float>(coordinates(random));
			const float y = static_cast<float>(coordinates(random));
			const float z = static_cast<float>(coordinates(random));
			const float extent = static_cast<float>(random() % 8);
			return Box{{x, y, z}, {x + extent, y + extent, z + extent}};
		};
		auto randomMask = [&]() {
			Mask mask;
			const auto count = random() % 5;
			for (unsigned int i = 0; i < count; ++i)
			{
				mask.set(random() % 128);
			}
			return mask;
		};
		auto matches = [](const std::optional<Mask> &filter, const Mask &candidate) {
			return !filter || (*filter & candidate).any();
		};
		int nextValue = 0;
		for (int step = 0; step < 4000; ++step)
		{
			SCOPED_TRACE(seed);
			SCOPED_TRACE(step);
			const auto operation = random() % 8;
			if (entries.empty() || (entries.size() < 384 && operation <= 1))
			{
				Entry entry{std::make_unique<TestLeaf>(randomBox(), nextValue++), randomMask(), randomMask()};
				entry.leaf->editCategories(entry.layers, entry.tags);
				tree.insert(*entry.leaf);
				entries.push_back(std::move(entry));
			}
			else
			{
				const auto index = random() % entries.size();
				auto &entry = entries[index];
				if (operation == 2 || operation == 3)
				{
					entry.leaf->bounds = randomBox();
					tree.update(*entry.leaf);
				}
				else if (operation == 4 || operation == 5)
				{
					entry.layers = randomMask();
					entry.tags = randomMask();
					entry.leaf->editCategories(entry.layers, entry.tags);
				}
				else if (operation == 6 || operation == 7)
				{
					if (operation == 6)
					{
						tree.remove(*entry.leaf);
						EXPECT_FALSE(tree.contains(*entry.leaf));
					}
					entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(index));
				}
			}
			ASSERT_EQ(tree.size(), entries.size());
			const Box bounds = step % 2 == 0 ? randomBox().merged(randomBox()) : Box{{-40, -40, -40}, {40, 40, 40}};
			const Mask layers = randomMask();
			const Mask tags = randomMask();
			const Tree::Filter filters[] = {{}, {layers, std::nullopt}, {std::nullopt, tags}, {layers, tags}};
			for (const auto &filter : filters)
			{
				std::set<int> expected;
				for (const auto &entry : entries)
				{
					ASSERT_TRUE(tree.contains(*entry.leaf));
					EXPECT_EQ(entry.leaf->layerMask(), entry.layers);
					EXPECT_EQ(entry.leaf->tagMask(), entry.tags);
					if (bounds.overlaps(entry.leaf->bounds) && matches(filter.layers, entry.layers) && matches(filter.tags, entry.tags))
					{
						expected.insert(entry.leaf->value);
					}
				}
				EXPECT_EQ(collectFiltered(tree, bounds, filter), expected);
			}
			if (step % 17 == 0)
			{
				EXPECT_EQ(collect(tree, bounds), collectFiltered(tree, bounds, {}));
			}
		}
		entries.clear();
		EXPECT_TRUE(tree.empty());
	}
}

TEST(BVHTest, ObjectExposesLeafCategoryMasksByConstReference)
{
	TestLeaf leaf(at(0), 1);
	const Tree::Object &object = leaf;
	EXPECT_TRUE(object.layerMask().none());
	EXPECT_TRUE(object.tagMask().none());
	const auto layers = Mask{}.set(63);
	const auto tags = Mask{}.set(127);
	leaf.editCategories(layers, tags);
	EXPECT_EQ(object.layerMask(), layers);
	EXPECT_EQ(object.tagMask(), tags);
	EXPECT_EQ(&object.layerMask(), &leaf.layerMask());
	EXPECT_EQ(&object.tagMask(), &leaf.tagMask());
	leaf.editCategories({}, {});
	EXPECT_TRUE(object.layerMask().none());
	EXPECT_TRUE(object.tagMask().none());
}

TEST(BVHTest, InsertionSamplesCategorySourcesWithoutPriorRefresh)
{
	Tree tree;
	TestLeaf leaf(at(0), 1);
	leaf.sourceLayers = category(63);
	leaf.sourceTags = category(127);
	EXPECT_TRUE(leaf.layerMask().none());
	EXPECT_TRUE(leaf.tagMask().none());
	tree.insert(leaf);
	EXPECT_EQ(leaf.layerMask(), leaf.sourceLayers);
	EXPECT_EQ(leaf.tagMask(), leaf.sourceTags);
	EXPECT_EQ(leaf.layerReads, 1u);
	EXPECT_EQ(leaf.tagReads, 1u);
	EXPECT_EQ(collectFiltered(tree, at(0), {leaf.sourceLayers, leaf.sourceTags}), (std::set<int>{1}));
	tree.remove(leaf);
	leaf.sourceLayers = category(0);
	leaf.sourceTags = category(64);
	tree.insert(leaf);
	EXPECT_EQ(leaf.layerMask(), leaf.sourceLayers);
	EXPECT_EQ(leaf.tagMask(), leaf.sourceTags);
	EXPECT_EQ(leaf.layerReads, 2u);
	EXPECT_EQ(leaf.tagReads, 2u);
	EXPECT_EQ(collectFiltered(tree, at(0), {leaf.sourceLayers, leaf.sourceTags}), (std::set<int>{1}));
}

TEST(BVHTest, QueriesAndGeometryUpdatesUseCachedCategoryMasks)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(0), 2);
	const auto layer = category(1);
	const auto tag = category(127);
	first.sourceLayers = layer;
	first.sourceTags = tag;
	second.sourceLayers = layer;
	tree.insert(first);
	tree.insert(second);
	first.sourceLayers = category(2);
	first.sourceTags = category(64);
	for (int i = 0; i < 10; ++i)
	{
		EXPECT_EQ(collect(tree, at(0)), (std::set<int>{1, 2}));
		EXPECT_EQ(collectFiltered(tree, at(0), {layer, tag}), (std::set<int>{1}));
		EXPECT_TRUE(collectFiltered(tree, at(0), {first.sourceLayers, first.sourceTags}).empty());
	}
	first.bounds = at(5);
	tree.update(first);
	EXPECT_EQ(collectFiltered(tree, at(5), {layer, tag}), (std::set<int>{1}));
	EXPECT_EQ(first.layerReads, 1u);
	EXPECT_EQ(first.tagReads, 1u);
	EXPECT_EQ(second.layerReads, 1u);
	EXPECT_EQ(second.tagReads, 1u);
	first.editCategories(first.sourceLayers, first.sourceTags);
	EXPECT_EQ(collectFiltered(tree, at(5), {first.sourceLayers, first.sourceTags}), (std::set<int>{1}));
	EXPECT_TRUE(collectFiltered(tree, at(5), {layer, tag}).empty());
	EXPECT_EQ(first.layerReads, 2u);
	EXPECT_EQ(first.tagReads, 2u);
	EXPECT_EQ(first.reads, 2u);
	EXPECT_EQ(second.layerReads, 1u);
	EXPECT_EQ(second.tagReads, 1u);
}

TEST(BVHTest, BranchPoolSupportsRepeatedGrowthShrinkAndReinsertion)
{
	Tree tree;
	std::vector<std::unique_ptr<TestLeaf>> leaves;
	const auto layers = category(63);
	const auto tags = category(127);
	const Box bounds{{-1000, -1000, -1000}, {1000, 1000, 1000}};
	for (int round = 0; round < 8; ++round)
	{
		std::set<int> expected;
		for (int i = 0; i < 128; ++i)
		{
			auto leaf = std::make_unique<TestLeaf>(at(static_cast<float>(i)), i);
			leaf->editCategories(layers, tags);
			tree.insert(*leaf);
			leaves.push_back(std::move(leaf));
			expected.insert(i);
		}
		EXPECT_EQ(tree.size(), expected.size());
		EXPECT_EQ(collectFiltered(tree, bounds, {layers, tags}), expected);
		for (int i = 0; i < 128; i += 2)
		{
			leaves[i].reset();
			expected.erase(i);
		}
		EXPECT_EQ(collectFiltered(tree, bounds, {layers, tags}), expected);
		for (int i = 1; i < 128; i += 2)
		{
			leaves[i]->bounds = at(static_cast<float>(-i));
			tree.update(*leaves[i]);
		}
		EXPECT_EQ(collectFiltered(tree, bounds, {layers, tags}), expected);
		for (int i = 1; i < 128; i += 2)
		{
			tree.remove(*leaves[i]);
		}
		EXPECT_TRUE(tree.empty());
		EXPECT_TRUE(collect(tree, bounds).empty());
		leaves.clear();
	}
}

TEST(BVHTest, LeafGeometryEditionRefreshesOnlyItsOwningTree)
{
	Tree first;
	Tree second;
	TestLeaf leaf(at(0), 1);
	TestLeaf neighbor(at(20), 2);
	first.insert(neighbor);
	first.insert(leaf);
	leaf.editBounds(at(10));
	EXPECT_TRUE(collect(first, at(0)).empty());
	EXPECT_EQ(collect(first, at(10)), (std::set<int>{1}));
	EXPECT_EQ(collect(first, at(20)), (std::set<int>{2}));
	EXPECT_TRUE(collect(second, at(10)).empty());
	EXPECT_EQ(leaf.reads, 2u);
	EXPECT_EQ(neighbor.reads, 1u);
	first.remove(leaf);
	leaf.editBounds(at(30));
	EXPECT_EQ(leaf.reads, 2u);
	second.insert(leaf);
	leaf.editBounds(at(40));
	EXPECT_TRUE(collect(second, at(30)).empty());
	EXPECT_EQ(collect(second, at(40)), (std::set<int>{1}));
	EXPECT_EQ(leaf.reads, 4u);
}

TEST(BVHTest, LeafGeometryEditionAfterTreeDestructionDoesNotSampleBounds)
{
	TestLeaf leaf(at(0), 1);
	{
		Tree tree;
		tree.insert(leaf);
	}
	leaf.editBounds(at(10));
	EXPECT_EQ(leaf.reads, 1u);
	Tree next;
	next.insert(leaf);
	EXPECT_EQ(collect(next, at(10)), (std::set<int>{1}));
}

TEST(BVHTest, InvalidLeafGeometryEditionPreservesPreviousIndex)
{
	Tree tree;
	TestLeaf leaf(at(0), 1);
	tree.insert(leaf);
	const Box invalid{{2, 0, 0}, {1, 1, 1}};
	EXPECT_THROW(leaf.editBounds(invalid), std::invalid_argument);
	EXPECT_EQ(collect(tree, at(0)), (std::set<int>{1}));
	EXPECT_TRUE(tree.contains(leaf));
	leaf.editBounds(at(10));
	EXPECT_TRUE(collect(tree, at(0)).empty());
	EXPECT_EQ(collect(tree, at(10)), (std::set<int>{1}));
}

TEST(BVHTest, NestedReadOnlyQueriesAndEarlyExitPreserveTraversal)
{
	Tree tree;
	std::vector<std::unique_ptr<TestLeaf>> leaves;
	const auto layer = spk::CategoryMask{}.set(3);
	for (int i = 0; i < 256; ++i)
	{
		leaves.push_back(std::make_unique<TestLeaf>(at(0), i));
		if (i % 2 == 0)
		{
			leaves.back()->editCategories(layer, {});
		}
		tree.insert(*leaves.back());
	}
	std::vector<const Tree::Leaf *> order;
	EXPECT_TRUE(tree.query(at(0), [&](const Tree::Leaf &leaf) {
		order.push_back(&leaf);
		return true;
	}));
	ASSERT_EQ(order.size(), leaves.size());

	std::size_t visited = 0;
	EXPECT_FALSE(tree.query(at(0), [&](const Tree::Leaf &leaf) {
		EXPECT_EQ(&leaf, order[visited]);
		std::size_t nestedCount = 0;
		EXPECT_TRUE(tree.query(at(0), {layer, std::nullopt}, [&](const Tree::Leaf &candidate) {
			EXPECT_TRUE((candidate.layerMask() & layer).any());
			++nestedCount;
			return true;
		}));
		EXPECT_EQ(nestedCount, 128u);
		++visited;
		return visited < 17;
	}));
	EXPECT_EQ(visited, 17u);

	const auto throwingVisitor = [](const Tree::Leaf &) -> bool {
		throw std::runtime_error("visitor failure");
	};
	EXPECT_THROW(tree.query(at(0), throwingVisitor), std::runtime_error);

	std::vector<const Tree::Leaf *> repeated;
	EXPECT_TRUE(tree.query(at(0), [&](const Tree::Leaf &leaf) {
		repeated.push_back(&leaf);
		return true;
	}));
	EXPECT_EQ(repeated, order);
}

TEST(BVHTest, BranchStorageSurvivesGrowthRemovalAndReuse)
{
	Tree tree;
	std::vector<std::unique_ptr<TestLeaf>> leaves;
	constexpr int count = 1025;
	const Box all{{-1, -1, -1}, {4096, 2, 2}};
	for (int i = 0; i < count; ++i)
	{
		leaves.push_back(std::make_unique<TestLeaf>(at(static_cast<float>(i * 3)), i));
		tree.insert(*leaves.back());
	}
	ASSERT_EQ(tree.size(), static_cast<std::size_t>(count));
	ASSERT_EQ(collect(tree, all).size(), leaves.size());

	for (int cycle = 0; cycle < 3; ++cycle)
	{
		for (int i = 0; i < count; i += 2)
		{
			tree.remove(*leaves[i]);
		}
		std::set<int> expected;
		for (int i = 1; i < count; i += 2)
		{
			expected.insert(i);
			EXPECT_TRUE(tree.contains(*leaves[i]));
		}
		EXPECT_EQ(collect(tree, all), expected);
		for (int i = 0; i < count; i += 2)
		{
			tree.insert(*leaves[i]);
		}
		ASSERT_EQ(tree.size(), leaves.size());
		EXPECT_EQ(collect(tree, all).size(), leaves.size());
		for (int i = 0; i < count; ++i)
		{
			EXPECT_EQ(collect(tree, leaves[i]->bounds), (std::set<int>{i}));
		}
	}
	leaves.clear();
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, RayTraversalPrunesCategoriesAndStopsAtVisitorRequest)
{
	Tree tree;
	TestLeaf first(at(0), 1);
	TestLeaf second(at(3), 2);
	TestLeaf outside(at(3, 5), 3);
	first.editCategories(spk::CategoryMask{1}, spk::CategoryMask{2});
	second.editCategories(spk::CategoryMask{2}, spk::CategoryMask{2});
	outside.editCategories(spk::CategoryMask{1}, spk::CategoryMask{2});
	tree.insert(first);
	tree.insert(second);
	tree.insert(outside);
	const spk::Geometry::Ray ray({-1, 0.5f, 0.5f}, {1, 0, 0}, 6);
	std::set<int> hits;
	EXPECT_TRUE(tree.queryRay(ray, {}, [&](const Tree::Leaf &leaf) {
		EXPECT_TRUE(hits.insert(static_cast<const TestLeaf &>(leaf).value).second);
		return true;
	}));
	EXPECT_EQ(hits, (std::set<int>{1, 2}));
	hits.clear();
	Tree::Filter filter;
	filter.layers = spk::CategoryMask{1};
	filter.tags = spk::CategoryMask{2};
	EXPECT_TRUE(tree.queryRay(ray, filter, [&](const Tree::Leaf &leaf) {
		hits.insert(static_cast<const TestLeaf &>(leaf).value);
		return true;
	}));
	EXPECT_EQ(hits, (std::set<int>{1}));
	int visits = 0;
	EXPECT_FALSE(tree.queryRay(ray, {}, [&](const Tree::Leaf &) {
		++visits;
		return false;
	}));
	EXPECT_EQ(visits, 1);
	EXPECT_EQ(first.reads, 1u);
	EXPECT_EQ(second.reads, 1u);
}
