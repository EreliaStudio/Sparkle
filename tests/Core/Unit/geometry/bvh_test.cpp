#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <vector>

#include "geometry/bvh.hpp"

namespace
{
	using Box = spk::Geometry::AxisAlignedBox;
	using Tree = spk::Geometry::BVH<int>;

	Box at(float x, float y = 0, float z = 0)
	{
		return {{x, y, z}, {x + 1, y + 1, z + 1}};
	}

	std::set<int> collect(const Tree &tree, const Box &bounds)
	{
		std::set<int> result;
		EXPECT_TRUE(tree.query(bounds, [&](int value) {
			EXPECT_TRUE(result.insert(value).second);
			return true;
		}));
		return result;
	}
}

TEST(BVHTest, EmptyTreeDoesNotVisitAnything)
{
	Tree tree;
	EXPECT_TRUE(tree.empty());
	EXPECT_EQ(tree.size(), 0u);
	EXPECT_EQ(tree.height(), 0u);
	EXPECT_FALSE(tree.contains({}));
	EXPECT_TRUE(collect(tree, at(0)).empty());
}

TEST(BVHTest, SingleLeafSupportsQueriesAndRemoval)
{
	Tree tree;
	const auto handle = tree.insert(at(0), 42);
	EXPECT_TRUE(tree.contains(handle));
	EXPECT_EQ(tree.size(), 1u);
	EXPECT_EQ(tree.height(), 0u);
	EXPECT_EQ(tree.value(handle), 42);
	EXPECT_EQ(tree.bounds(handle), at(0));
	EXPECT_EQ(collect(tree, at(0)), (std::set<int>{42}));
	EXPECT_TRUE(collect(tree, at(3)).empty());
	tree.remove(handle);
	EXPECT_TRUE(tree.empty());
	EXPECT_FALSE(tree.contains(handle));
	EXPECT_TRUE(collect(tree, at(0)).empty());
}

TEST(BVHTest, ClosedOverlapIncludesTouchingLeaves)
{
	Tree tree;
	const auto first = tree.insert(at(0), 1);
	const auto second = tree.insert(at(2), 2);
	EXPECT_EQ(collect(tree, at(1)), (std::set<int>{1, 2}));
	EXPECT_TRUE(tree.contains(first));
	EXPECT_TRUE(tree.contains(second));
}

TEST(BVHTest, UpdatePreservesHandleAndValue)
{
	Tree tree;
	const auto moved = tree.insert(at(0), 1);
	const auto other = tree.insert(at(5), 2);
	tree.update(moved, at(10));
	EXPECT_TRUE(tree.contains(moved));
	EXPECT_TRUE(tree.contains(other));
	EXPECT_EQ(tree.value(moved), 1);
	EXPECT_EQ(tree.bounds(moved), at(10));
	EXPECT_TRUE(collect(tree, at(0)).empty());
	EXPECT_EQ(collect(tree, at(10)), (std::set<int>{1}));
	EXPECT_EQ(collect(tree, at(5)), (std::set<int>{2}));
	tree.update(moved, at(10));
	EXPECT_EQ(tree.size(), 2u);
}

TEST(BVHTest, SingleLeafUpdateKeepsHandle)
{
	Tree tree;
	const auto handle = tree.insert(at(0), 1);
	tree.update(handle, at(-10));
	EXPECT_TRUE(tree.contains(handle));
	EXPECT_TRUE(collect(tree, at(0)).empty());
	EXPECT_EQ(collect(tree, at(-10)), (std::set<int>{1}));
}

TEST(BVHTest, StaleHandleCannotAccessRecycledLeaf)
{
	Tree tree;
	const auto old = tree.insert(at(0), 1);
	tree.remove(old);
	const auto replacement = tree.insert(at(0), 2);
	EXPECT_EQ(old.index, replacement.index);
	EXPECT_NE(old.generation, replacement.generation);
	EXPECT_FALSE(tree.contains(old));
	EXPECT_THROW(tree.remove(old), std::invalid_argument);
	EXPECT_THROW(tree.update(old, at(5)), std::invalid_argument);
	EXPECT_THROW(static_cast<void>(tree.value(old)), std::invalid_argument);
	EXPECT_THROW(static_cast<void>(tree.bounds(old)), std::invalid_argument);
	EXPECT_EQ(tree.value(replacement), 2);
}

TEST(BVHTest, InvalidBoundsDoNotMutateTree)
{
	Tree tree;
	const auto valid = tree.insert(at(0), 1);
	const Box inverted{{1, 0, 0}, {0, 1, 1}};
	const Box nonFinite{{0, 0, 0}, {(std::numeric_limits<float>::infinity)(), 1, 1}};
	EXPECT_THROW(static_cast<void>(tree.insert(inverted, 2)), std::invalid_argument);
	EXPECT_THROW(static_cast<void>(tree.insert(nonFinite, 2)), std::invalid_argument);
	EXPECT_THROW(tree.update(valid, inverted), std::invalid_argument);
	EXPECT_THROW(tree.query(inverted, [](int) {
		return true;
	}), std::invalid_argument);
	EXPECT_EQ(tree.size(), 1u);
	EXPECT_EQ(tree.bounds(valid), at(0));
}

TEST(BVHTest, VisitorCanStopAfterFirstCandidate)
{
	Tree tree;
	const auto first = tree.insert(at(0), 1);
	const auto second = tree.insert(at(0), 2);
	int calls = 0;
	EXPECT_FALSE(tree.query(at(0), [&](int) {
		++calls;
		return false;
	}));
	EXPECT_EQ(calls, 1);
	EXPECT_TRUE(tree.contains(first));
	EXPECT_TRUE(tree.contains(second));
	EXPECT_EQ(collect(tree, at(0)), (std::set<int>{1, 2}));
}

TEST(BVHTest, IdenticalPayloadsStillHaveDistinctLeaves)
{
	Tree tree;
	const auto first = tree.insert(at(0), 7);
	const auto second = tree.insert(at(0), 7);
	EXPECT_NE(first, second);
	int calls = 0;
	EXPECT_TRUE(tree.query(at(0), [&](int value) {
		EXPECT_EQ(value, 7);
		++calls;
		return true;
	}));
	EXPECT_EQ(calls, 2);
	tree.remove(first);
	EXPECT_TRUE(tree.contains(second));
	EXPECT_EQ(tree.size(), 1u);
}

TEST(BVHTest, MoveOnlyPayloadRemainsAvailableAfterUpdate)
{
	spk::Geometry::BVH<std::unique_ptr<int>> tree;
	const auto handle = tree.insert(at(0), std::make_unique<int>(9));
	tree.update(handle, at(5));
	EXPECT_EQ(*tree.value(handle), 9);
	int calls = 0;
	EXPECT_TRUE(tree.query(at(5), [&](const std::unique_ptr<int> &value) {
		EXPECT_EQ(*value, 9);
		++calls;
		return true;
	}));
	EXPECT_EQ(calls, 1);
	tree.remove(handle);
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, OrderedInsertionRemainsBalancedAndHandlesStayValid)
{
	Tree tree;
	std::vector<Tree::Handle> handles;
	constexpr int count = 2048;
	for (int i = 0; i < count; ++i)
	{
		handles.push_back(tree.insert(at(static_cast<float>(i * 3)), i));
	}
	EXPECT_LE(tree.height(), 2u * static_cast<std::size_t>(std::ceil(std::log2(count))));
	for (int i = 0; i < count; ++i)
	{
		ASSERT_TRUE(tree.contains(handles[i]));
		EXPECT_EQ(tree.value(handles[i]), i);
		EXPECT_EQ(collect(tree, at(static_cast<float>(i * 3))), (std::set<int>{i}));
	}
	for (int i = 0; i < count; i += 2)
	{
		tree.remove(handles[i]);
	}
	EXPECT_EQ(tree.size(), static_cast<std::size_t>(count / 2));
	for (int i = 1; i < count; i += 2)
	{
		EXPECT_TRUE(tree.contains(handles[i]));
		tree.remove(handles[i]);
	}
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, IdenticalBoundsDoNotDegenerateIntoAChain)
{
	Tree tree;
	std::vector<Tree::Handle> handles;
	for (int i = 0; i < 1024; ++i)
	{
		handles.push_back(tree.insert(at(0), i));
	}
	EXPECT_LE(tree.height(), 20u);
	EXPECT_EQ(collect(tree, at(0)).size(), 1024u);
	for (const auto handle : handles)
	{
		tree.remove(handle);
	}
	EXPECT_TRUE(tree.empty());
}

TEST(BVHTest, SeededMixedOperationsMatchBruteForce)
{
	struct Entry
	{
		Tree::Handle handle;
		Box bounds;
		int value;
	};

	Tree tree;
	std::vector<Entry> entries;
	std::mt19937 random(0xB12345u);
	std::uniform_int_distribution<int> coordinates(-100, 100);
	auto randomBox = [&]() {
		return at(static_cast<float>(coordinates(random)), static_cast<float>(coordinates(random)), static_cast<float>(coordinates(random)));
	};
	int nextValue = 0;
	for (int step = 0; step < 3000; ++step)
	{
		const auto operation = random() % 3;
		if (entries.empty() || operation == 0)
		{
			const Box bounds = randomBox();
			entries.push_back({tree.insert(bounds, nextValue), bounds, nextValue});
			++nextValue;
		}
		else
		{
			const auto index = random() % entries.size();
			Entry &entry = entries[index];
			if (operation == 1)
			{
				entry.bounds = randomBox();
				tree.update(entry.handle, entry.bounds);
				ASSERT_TRUE(tree.contains(entry.handle));
			}
			else
			{
				const auto stale = entry.handle;
				tree.remove(stale);
				EXPECT_FALSE(tree.contains(stale));
				entries[index] = entries.back();
				entries.pop_back();
			}
		}

		EXPECT_EQ(tree.size(), entries.size());
		const Box start = randomBox();
		const Box query = start.merged(randomBox());
		std::set<int> expected;
		for (const Entry &entry : entries)
		{
			ASSERT_TRUE(tree.contains(entry.handle));
			EXPECT_EQ(tree.bounds(entry.handle), entry.bounds);
			EXPECT_EQ(tree.value(entry.handle), entry.value);
			if (query.overlaps(entry.bounds))
			{
				expected.insert(entry.value);
			}
		}
		EXPECT_EQ(collect(tree, query), expected);
	}
	for (const Entry &entry : entries)
	{
		tree.remove(entry.handle);
	}
	EXPECT_TRUE(tree.empty());
}
