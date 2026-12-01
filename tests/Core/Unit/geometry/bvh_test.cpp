#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "geometry/bvh.hpp"

namespace
{
	using Box = spk::Geometry::AxisAlignedBox;
	using Tree = spk::Geometry::BVH;

	class TestLeaf final : public Tree::Leaf
	{
	public:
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
	first.setCategoryMasks(layer, {});
	second.setCategoryMasks({}, tag);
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
	first.setCategoryMasks(layer, tag);
	EXPECT_EQ(count({layer, tag}), 1);
	EXPECT_EQ(first.reads, 1u);
	first.setCategoryMasks({}, {});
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
		const auto mask = registry.mask(names);
		EXPECT_EQ(mask.count(), 1u);
		EXPECT_TRUE((combined & mask).none());
		EXPECT_EQ(registry.mask(names), mask);
		combined |= mask;
	}
	EXPECT_TRUE(combined.all());
	EXPECT_THROW((void)registry.mask({"overflow"}), std::length_error);
}
