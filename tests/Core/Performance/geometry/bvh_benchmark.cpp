#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "geometry/detail/bvh.hpp"

namespace
{
	using Tree = spk::Geometry::Detail::BVH;
	using Box = spk::Geometry::AxisAlignedBox;
	using Mask = spk::CategoryMask;
	using Clock = std::chrono::steady_clock;

	constexpr std::uint32_t Seed = 0x5A17B1u;
	constexpr std::size_t BatchSize = 256;
	constexpr std::size_t QuerySamples = 4096;

	std::string scenario()
	{
		return ::testing::UnitTest::GetInstance()->current_test_info()->name();
	}

	class Leaf final : public Tree::Leaf
	{
	private:
		Mask _layers;
		Mask _tags;

	protected:
		[[nodiscard]] Mask getLayerMask() const noexcept override
		{
			return _layers;
		}

		[[nodiscard]] Mask getTagMask() const noexcept override
		{
			return _tags;
		}

	public:
		Box bounds;
		std::size_t id;

		Leaf(std::size_t id, const Box &bounds) :
			_layers(Mask{}.set(id % 16)),
			_tags(Mask{}.set((id / 16) % 8 + 64)),
			bounds(bounds),
			id(id)
		{
		}

		Leaf() :
			Leaf(0, {})
		{
		}

		// Only used before insertion by the allocation-layout diagnostic.
		void initialize(std::size_t leafId, const Box &leafBounds)
		{
			id = leafId;
			bounds = leafBounds;
			_layers = Mask{}.set(id % 16);
			_tags = Mask{}.set((id / 16) % 8 + 64);
		}

		[[nodiscard]] const Box &boundingBox() const override
		{
			return bounds;
		}

		void changeCategories() noexcept
		{
			_layers <<= 1;
			_tags >>= 1;
			refreshCategoryMasks();
		}
	};

	using Leaves = std::vector<std::unique_ptr<Leaf>>;

	// Initial Release measurements on Linux and Windows (CI 46655879340).
	// These are regression ceilings, not exact timings. Leave headroom for
	// runner variability and tighten when a faster implementation is validated.
	struct TimeBudget
	{
		std::string_view operation;
		double ns1000;
		double ns10000;
		double ns100000;
		double nsClustered;
	};

	constexpr std::array TimeBudgets{
		TimeBudget{"cold_insert", 900, 1400, 2200, 2200},
		TimeBudget{"recycled_insert", 800, 1100, 2000, 2000},
		TimeBudget{"streaming_insert", 800, 1100, 1800, 1800},
		TimeBudget{"streaming_remove", 400, 700, 1500, 1500},
		TimeBudget{"remove_all", 350, 600, 1400, 1400},
		TimeBudget{"unchanged_update", 40, 70, 180, 180},
		TimeBudget{"small_moves", 900, 1400, 2800, 2800},
		TimeBudget{"large_moves", 900, 1400, 2500, 2500},
		TimeBudget{"category_updates", 300, 300, 800, 800},
		TimeBudget{"local_overlaps", 2500, 6000, 55000, 100000},
		TimeBudget{"local_filtered", 500, 2200, 20000, 2500},
		TimeBudget{"first_overlap", 300, 800, 1800, 1800},
		TimeBudget{"spatial_miss", 30, 30, 30, 30},
		TimeBudget{"category_miss", 30, 30, 30, 30},
		TimeBudget{"full_scan", 30000, 800000, 35000000, 35000000},
		TimeBudget{"full_scan_filtered", 2500, 60000, 3500000, 250000},
		TimeBudget{"unique_overlap_pairs", 1800, 3500, 22000, 100000},
		TimeBudget{"dense_overlaps", 0, 0, 16000000, 16000000},
		TimeBudget{"dense_filtered", 0, 0, 1600000, 1600000},
		TimeBudget{"dense_first_overlap", 0, 0, 350, 350},
	};

	void expectTimeBudget(const std::string &name, std::size_t leaves, double mean, double p95)
	{
		const auto found = std::find_if(TimeBudgets.begin(), TimeBudgets.end(), [&](const TimeBudget &budget) {
			return budget.operation == name;
		});
		ASSERT_NE(found, TimeBudgets.end()) << name;
		double limit = found->ns100000;
		if (scenario() == "Clustered100000")
		{
			limit = found->nsClustered;
		}
		else if (leaves == 1000)
		{
			limit = found->ns1000;
		}
		else if (leaves == 10000)
		{
			limit = found->ns10000;
		}
		ASSERT_GT(limit, 0.0) << name;
		EXPECT_LE(mean, limit) << name << " mean ns/op, " << leaves << " leaves";
		EXPECT_LE(p95, 2.0 * limit) << name << " p95 batch ns/op, " << leaves << " leaves";
	}

	void expectBalanced(const Tree &tree)
	{
		const auto leaves = tree.size();
		const auto height = leaves == 0 ? 0u : 2u * std::bit_width(leaves - 1);
		EXPECT_LE(tree.height(), height);
		std::cout << "[BVH benchmark] topology | scenario=" << scenario() << " | leaves=" << leaves
				  << " | height=" << tree.height() << " | max_height=" << height << '\n';
	}

	struct Sample
	{
		double nanoseconds;
		std::size_t operations;
	};

	class Measurements
	{
	private:
		std::vector<Sample> _samples;

	public:
		template <typename Action>
		void batch(std::size_t count, Action &&action)
		{
			const auto start = Clock::now();
			for (std::size_t i = 0; i < count; ++i)
			{
				action(i);
			}
			const double elapsed = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
			_samples.push_back({elapsed, count});
		}

		template <typename Action>
		void run(std::size_t count, Action &&action)
		{
			_samples.reserve(_samples.size() + (count + BatchSize - 1) / BatchSize);
			for (std::size_t first = 0; first < count; first += BatchSize)
			{
				const auto length = (std::min)(BatchSize, count - first);
				batch(length, [&](std::size_t i) {
					action(first + i);
				});
			}
		}

		void report(const std::string &name, std::size_t leaves, std::uint64_t hits = 0, bool enforceBudget = true) const
		{
			ASSERT_FALSE(_samples.empty());
			std::vector<double> averages;
			averages.reserve(_samples.size());
			double totalNs = 0.0;
			std::size_t operations = 0;
			for (const auto &sample : _samples)
			{
				averages.push_back(sample.nanoseconds / static_cast<double>(sample.operations));
				totalNs += sample.nanoseconds;
				operations += sample.operations;
			}
			std::sort(averages.begin(), averages.end());
			const auto percentile = [&](std::size_t p) {
				return averages[(averages.size() * p + 99) / 100 - 1];
			};
			const double mean = totalNs / static_cast<double>(operations);
			const double batchMean = std::accumulate(averages.begin(), averages.end(), 0.0) / averages.size();
			double variance = 0.0;
			for (const double value : averages)
			{
				variance += (value - batchMean) * (value - batchMean);
			}
			const double deviation = std::sqrt(variance / averages.size());
			std::cout << std::fixed << std::setprecision(3)
					  << "[BVH benchmark] " << name << " | scenario=" << scenario() << " | leaves=" << leaves
					  << " | operations=" << operations << " | batches=" << averages.size()
					  << " | mean_ns/op=" << mean << " | min_batch_ns/op=" << averages.front() << " | batch_stddev_ns/op=" << deviation << " | p50_batch_ns/op=" << percentile(50)
					  << " | p95_batch_ns/op=" << percentile(95) << " | p99_batch_ns/op=" << percentile(99)
					  << " | max_batch_ns/op=" << averages.back()
					  << " | total_ms=" << totalNs / 1e6 << " | ops/s=" << (mean > 0.0 ? 1e9 / mean : 0.0)
					  << " | candidates=" << hits << '\n';
			::testing::Test::RecordProperty(name + "_operations", std::to_string(operations));
			::testing::Test::RecordProperty(name + "_mean_ns", std::to_string(mean));
			::testing::Test::RecordProperty(name + "_p95_batch_ns", std::to_string(percentile(95)));
			::testing::Test::RecordProperty(name + "_total_ms", std::to_string(totalNs / 1e6));
			::testing::Test::RecordProperty(name + "_candidates", std::to_string(hits));
			if (enforceBudget)
			{
				expectTimeBudget(name, leaves, mean, percentile(95));
			}
		}
	};

	[[nodiscard]] Box cube(float x, float y, float z, float size)
	{
		return {{x, y, z}, {x + size, y + size, z + size}};
	}

	[[nodiscard]] Leaves makeLeaves(std::size_t count, bool clustered)
	{
		Leaves leaves;
		leaves.reserve(count);
		std::mt19937 random(Seed);
		for (std::size_t i = 0; i < count; ++i)
		{
			Box bounds;
			if (clustered)
			{
				const float offset = static_cast<float>(i % 16) * 32.0f;
				const float x = offset + static_cast<float>(random() % 256) / 16.0f;
				const float y = static_cast<float>(random() % 256) / 16.0f;
				const float z = static_cast<float>(random() % 256) / 16.0f;
				bounds = cube(x, y, z, 0.5f + static_cast<float>(random() % 48) / 16.0f);
			}
			else
			{
				bounds = cube(
					static_cast<float>(i % 100) * 2.0f,
					static_cast<float>((i / 100) % 100) * 2.0f,
					static_cast<float>(i / 10000) * 2.0f,
					2.25f);
			}
			leaves.push_back(std::make_unique<Leaf>(i, bounds));
		}
		return leaves;
	}

	[[nodiscard]] bool matches(const std::optional<Mask> &filter, const Mask &candidate)
	{
		return !filter || (*filter & candidate).any();
	}

	// Independent closed AABB test, avoiding the production overlap helper.
	[[nodiscard]] bool overlaps(const Box &a, const Box &b)
	{
		return !(a.maximum.x < b.minimum.x || b.maximum.x < a.minimum.x || a.maximum.y < b.minimum.y || b.maximum.y < a.minimum.y || a.maximum.z < b.minimum.z || b.maximum.z < a.minimum.z);
	}

	[[nodiscard]] std::vector<std::size_t> bruteForce(const Leaves &leaves, const Box &bounds, const Tree::Filter &filter)
	{
		std::vector<std::size_t> result;
		for (const auto &leaf : leaves)
		{
			if (overlaps(leaf->bounds, bounds) && matches(filter.layers, leaf->layerMask()) && matches(filter.tags, leaf->tagMask()))
			{
				result.push_back(leaf->id);
			}
		}
		return result;
	}

	void validateQuery(const Tree &tree, const Leaves &leaves, const Box &bounds, const Tree::Filter &filter)
	{
		std::vector<std::size_t> actual;
		EXPECT_TRUE(tree.query(bounds, filter, [&](const Tree::Leaf &leaf) {
			actual.push_back(static_cast<const Leaf &>(leaf).id);
			return true;
		}));
		std::sort(actual.begin(), actual.end());
		EXPECT_EQ(actual, bruteForce(leaves, bounds, filter));
	}

	void measureQueries(
		const Tree &tree,
		const Leaves &leaves,
		const std::string &name,
		const std::vector<Box> &queries,
		const Tree::Filter &filter = {},
		bool stopAtFirst = false)
	{
		ASSERT_FALSE(queries.empty());
		// Exhaustive comparisons are deliberately outside the measured workload.
		for (std::size_t i = 0; i < queries.size(); i += (std::max)(std::size_t{1}, queries.size() / 16))
		{
			validateQuery(tree, leaves, queries[i], filter);
			if (stopAtFirst)
			{
				std::size_t hits = 0;
				const bool completed = tree.query(queries[i], filter, [&](const Tree::Leaf &) {
					++hits;
					return false;
				});
				const bool expectedHit = !bruteForce(leaves, queries[i], filter).empty();
				EXPECT_EQ(hits, expectedHit ? 1u : 0u);
				EXPECT_EQ(completed, !expectedHit);
			}
		}
		std::uint64_t hits = 0;
		Measurements measurements;
		for (int repeat = 0; repeat < 5; ++repeat)
		{
			measurements.run(queries.size(), [&](std::size_t i) {
				tree.query(queries[i], filter, [&](const Tree::Leaf &) {
					++hits;
					return !stopAtFirst;
				});
			});
		}
		measurements.report(name, leaves.size(), hits);
	}

	void measureScene(std::size_t count, bool clustered)
	{
		auto leaves = makeLeaves(count, clustered);
		Tree tree;
		std::vector<std::size_t> order(count);
		std::iota(order.begin(), order.end(), std::size_t{0});
		std::mt19937 random(Seed);
		std::shuffle(order.begin(), order.end(), random);

		Measurements coldInsert;
		coldInsert.run(count, [&](std::size_t i) {
			tree.insert(*leaves[order[i]]);
		});
		coldInsert.report("cold_insert", count);
		ASSERT_EQ(tree.size(), count);
		::testing::Test::RecordProperty("initial_height", std::to_string(tree.height()));
		expectBalanced(tree);

		std::vector<Box> local, misses;
		local.reserve(QuerySamples);
		misses.reserve(QuerySamples);
		for (std::size_t i = 0; i < QuerySamples; ++i)
		{
			local.push_back(leaves[order[i % count]]->bounds);
			// Outside all scene bounds, including after movement.
			misses.push_back(cube(-1000.0f - static_cast<float>(i), -1000.0f, -1000.0f, 1.0f));
		}
		const Tree::Filter filter{Mask{}.set(3), Mask{}.set(66)};
		measureQueries(tree, leaves, "local_overlaps", local);
		measureQueries(tree, leaves, "local_filtered", local, filter);
		measureQueries(tree, leaves, "first_overlap", local, {}, true);
		measureQueries(tree, leaves, "spatial_miss", misses);
		measureQueries(tree, leaves, "category_miss", local, {Mask{}.set(127), std::nullopt});
		const Box world{{-2048, -2048, -2048}, {2048, 2048, 2048}};
		measureQueries(tree, leaves, "full_scan", std::vector<Box>(32, world));
		measureQueries(tree, leaves, "full_scan_filtered", std::vector<Box>(32, world), filter);

		// A complete broad-phase pass: one query per object, unique pairs only.
		// Use a small independent sample for exact candidate identities.
		for (std::size_t i = 0; i < count; i += (std::max)(std::size_t{1}, count / 16))
		{
			validateQuery(tree, leaves, leaves[i]->bounds, {});
		}
		Measurements pairs;
		std::uint64_t pairCount = 0;
		for (int repeat = 0; repeat < 3; ++repeat)
		{
			pairs.run(count, [&](std::size_t i) {
				tree.query(leaves[i]->bounds, [&](const Tree::Leaf &candidate) {
					pairCount += static_cast<const Leaf &>(candidate).id > i;
					return true;
				});
			});
		}
		EXPECT_GT(pairCount, 0u);
		pairs.report("unique_overlap_pairs", count, pairCount);

		Measurements unchanged;
		unchanged.run(count, [&](std::size_t i) {
			tree.update(*leaves[order[i]]);
		});
		unchanged.report("unchanged_update", count);

		Measurements smallMoves;
		for (int repeat = 0; repeat < 3; ++repeat)
		{
			smallMoves.run(count, [&](std::size_t i) {
				auto &leaf = *leaves[order[i]];
				const spk::Vector3 delta{0.125f, -0.25f, 0.125f};
				leaf.bounds.minimum += delta;
				leaf.bounds.maximum += delta;
				tree.update(leaf);
			});
		}
		smallMoves.report("small_moves", count);
		expectBalanced(tree);
		ASSERT_EQ(tree.size(), count);
		for (std::size_t i = 0; i < count; i += (std::max)(std::size_t{1}, count / 16))
		{
			validateQuery(tree, leaves, leaves[i]->bounds, {});
		}

		Measurements teleports;
		teleports.run(count, [&](std::size_t i) {
			auto &leaf = *leaves[order[i]];
			const spk::Vector3 delta{static_cast<float>(i % 11) * 7.0f - 35.0f, 64.0f, 32.0f};
			leaf.bounds.minimum += delta;
			leaf.bounds.maximum += delta;
			tree.update(leaf);
		});
		teleports.report("large_moves", count);
		expectBalanced(tree);
		for (std::size_t i = 0; i < count; i += (std::max)(std::size_t{1}, count / 16))
		{
			validateQuery(tree, leaves, leaves[i]->bounds, {});
		}

		Measurements categories;
		categories.run(count, [&](std::size_t i) {
			leaves[order[i]]->changeCategories();
		});
		categories.report("category_updates", count);
		expectBalanced(tree);
		validateQuery(tree, leaves, world, filter);

		// Simulate streaming: remove and reinsert 10% while the rest stays indexed.
		const auto churnCount = count / 10;
		Measurements churnRemove, churnInsert;
		for (int repeat = 0; repeat < 5; ++repeat)
		{
			const auto start = static_cast<std::size_t>(repeat) * churnCount;
			churnRemove.run(churnCount, [&](std::size_t i) {
				tree.remove(*leaves[order[start + i]]);
			});
			ASSERT_EQ(tree.size(), count - churnCount);
			churnInsert.run(churnCount, [&](std::size_t i) {
				tree.insert(*leaves[order[start + i]]);
			});
			ASSERT_EQ(tree.size(), count);
		}
		churnRemove.report("streaming_remove", count);
		churnInsert.report("streaming_insert", count);
		expectBalanced(tree);
		validateQuery(tree, leaves, world, {});
		validateQuery(tree, leaves, world, filter);

		Measurements remove;
		remove.run(count, [&](std::size_t i) {
			tree.remove(*leaves[order[i]]);
		});
		remove.report("remove_all", count);
		expectBalanced(tree);
		ASSERT_TRUE(tree.empty());

		Measurements warmInsert;
		warmInsert.run(count, [&](std::size_t i) {
			tree.insert(*leaves[order[i]]);
		});
		warmInsert.report("recycled_insert", count);
		expectBalanced(tree);
		ASSERT_EQ(tree.size(), count);
		validateQuery(tree, leaves, world, {});
	}
	// A controlled model, not a replacement for the production BVH.
	// All layouts use the same logical topology, bounds and traversal.
	struct DiagnosticNode
	{
		const DiagnosticNode *parent = nullptr;
		DiagnosticNode *left = nullptr;
		DiagnosticNode *right = nullptr;
		Box bounds;
		Mask layers;
		Mask tags;
		std::size_t height = 0;
	};

	using DiagnosticNodeContainer = std::vector<DiagnosticNode *>;

	DiagnosticNode *buildDiagnosticTree(
		const DiagnosticNodeContainer &nodes,
		std::size_t &cursor,
		std::size_t leafCount,
		const Box &bounds,
		const DiagnosticNode *parent = nullptr)
	{
		auto *node = nodes[cursor++];
		node->parent = parent;
		node->bounds = bounds;
		node->layers.set();
		node->tags.set();
		if (leafCount > 1)
		{
			const auto leftCount = leafCount / 2;
			node->left = buildDiagnosticTree(nodes, cursor, leftCount, bounds, node);
			node->right = buildDiagnosticTree(nodes, cursor, leafCount - leftCount, bounds, node);
			node->height = 1 + (std::max)(node->left->height, node->right->height);
		}
		return node;
	}

	template <bool CheckBounds>
	std::uint64_t traverseDiagnosticTree(const DiagnosticNode *root, const Box &bounds)
	{
		std::uint64_t hits = 0;
		const DiagnosticNode *current = root;
		const DiagnosticNode *previous = nullptr;
		while (current != nullptr)
		{
			const DiagnosticNode *next = current->parent;
			if (previous == current->parent)
			{
				if (!CheckBounds || current->bounds.overlaps(bounds))
				{
					if (current->height == 0)
					{
						++hits;
					}
					else
					{
						next = current->left;
					}
				}
			}
			else if (current->height != 0 && previous == current->left)
			{
				next = current->right;
			}
			previous = current;
			current = next;
		}
		return hits;
	}

	struct DiagnosticCase
	{
		std::string name;
		std::function<std::uint64_t(const Box &)> query;
		Measurements measurements;
		std::uint64_t hits = 0;

		DiagnosticCase(std::string name, std::function<std::uint64_t(const Box &)> query) :
			name(std::move(name)),
			query(std::move(query))
		{
		}
	};

	void measureDiagnosticCases(std::vector<DiagnosticCase> &cases, std::size_t leafCount)
	{
		constexpr std::size_t QueriesPerBatch = 32;
		constexpr std::size_t Repeats = 7;
		std::array<Box, QueriesPerBatch> queries;
		for (std::size_t i = 0; i < queries.size(); ++i)
		{
			const float margin = static_cast<float>(i) / 32.0f;
			queries[i] = cube(-margin, -margin, -margin, 2.0f + 2.0f * margin);
		}
		for (auto &entry : cases)
		{
			// Warm up and verify the result outside the timed region.
			for (const auto &query : queries)
			{
				ASSERT_EQ(entry.query(query), leafCount) << entry.name;
			}
		}
		for (std::size_t repeat = 0; repeat < Repeats; ++repeat)
		{
			// Rotate execution order to reduce systematic cache/thermal bias.
			for (std::size_t offset = 0; offset < cases.size(); ++offset)
			{
				auto &entry = cases[(repeat + offset) % cases.size()];
				entry.measurements.batch(queries.size(), [&](std::size_t i) {
					std::atomic_signal_fence(std::memory_order_seq_cst);
					entry.hits += entry.query(queries[i]);
					std::atomic_signal_fence(std::memory_order_seq_cst);
				});
			}
		}
		for (const auto &entry : cases)
		{
			EXPECT_EQ(entry.hits, leafCount * QueriesPerBatch * Repeats) << entry.name;
			entry.measurements.report(entry.name, leafCount, entry.hits, false);
		}
	}
}

TEST(BVHBenchmark, Grid1000)
{
	measureScene(1000, false);
}

TEST(BVHBenchmark, Grid10000)
{
	measureScene(10000, false);
}

TEST(BVHBenchmark, Grid100000)
{
	measureScene(100000, false);
}

TEST(BVHBenchmark, Clustered100000)
{
	measureScene(100000, true);
}

TEST(BVHBenchmark, FullyOverlapping100000)
{
	auto leaves = makeLeaves(100000, false);
	Tree tree;
	const Box bounds = cube(0, 0, 0, 2);
	for (auto &leaf : leaves)
	{
		leaf->bounds = bounds;
		tree.insert(*leaf);
	}
	ASSERT_EQ(tree.size(), leaves.size());
	expectBalanced(tree);
	const std::vector<Box> queries(32, bounds);
	measureQueries(tree, leaves, "dense_overlaps", queries);
	measureQueries(tree, leaves, "dense_filtered", queries, {Mask{}.set(3), Mask{}.set(66)});
	measureQueries(tree, leaves, "dense_first_overlap", queries, {}, true);
}

TEST(BVHBenchmark, TraversalLayout100000)
{
	constexpr std::size_t LeafCount = 100000;
	constexpr std::size_t NodeCount = 2 * LeafCount - 1;
	const Box bounds = cube(0, 0, 0, 2);

	// Production BVH: identical insertion order and leaf geometry, changing
	// only how the externally owned leaves are allocated. Branches still use
	// the production allocator.
	auto heapLeaves = makeLeaves(LeafCount, false);
	auto packedLeaves = std::make_unique<Leaf[]>(LeafCount);
	Tree heapTree;
	Tree packedTree;
	for (std::size_t i = 0; i < LeafCount; ++i)
	{
		heapLeaves[i]->bounds = bounds;
		packedLeaves[i].initialize(i, bounds);
		heapTree.insert(*heapLeaves[i]);
		packedTree.insert(packedLeaves[i]);
	}
	ASSERT_EQ(heapTree.size(), LeafCount);
	ASSERT_EQ(packedTree.size(), LeafCount);
	ASSERT_EQ(heapTree.height(), packedTree.height());

	// Synthetic model: preorder contiguous, contiguous but randomly
	// linked, and independently allocated nodes with random logical order.
	std::vector<DiagnosticNode> packedNodes(NodeCount);
	std::vector<DiagnosticNode> shuffledNodes(NodeCount);
	std::vector<std::unique_ptr<DiagnosticNode>> heapNodes;
	heapNodes.reserve(NodeCount);
	DiagnosticNodeContainer packedOrder, shuffledOrder, heapOrder;
	packedOrder.reserve(NodeCount);
	shuffledOrder.reserve(NodeCount);
	heapOrder.reserve(NodeCount);
	for (std::size_t i = 0; i < NodeCount; ++i)
	{
		packedOrder.push_back(&packedNodes[i]);
		shuffledOrder.push_back(&shuffledNodes[i]);
		heapNodes.push_back(std::make_unique<DiagnosticNode>());
		heapOrder.push_back(heapNodes.back().get());
	}
	std::mt19937 random(Seed);
	std::shuffle(shuffledOrder.begin(), shuffledOrder.end(), random);
	random.seed(Seed);
	std::shuffle(heapOrder.begin(), heapOrder.end(), random);

	std::size_t cursor = 0;
	const auto *packedRoot = buildDiagnosticTree(packedOrder, cursor, LeafCount, bounds);
	ASSERT_EQ(cursor, NodeCount);
	cursor = 0;
	const auto *shuffledRoot = buildDiagnosticTree(shuffledOrder, cursor, LeafCount, bounds);
	ASSERT_EQ(cursor, NodeCount);
	cursor = 0;
	const auto *heapRoot = buildDiagnosticTree(heapOrder, cursor, LeafCount, bounds);
	ASSERT_EQ(cursor, NodeCount);

	std::vector<Box> linearBounds(LeafCount, bounds);
	std::cout << "[BVH diagnostic] layout | leaves=" << LeafCount << " | model_nodes=" << NodeCount
			  << " | model_node_bytes=" << sizeof(DiagnosticNode) << " | production_leaf_bytes=" << sizeof(Leaf)
			  << " | production_height=" << heapTree.height() << " | model_height=" << packedRoot->height << '\n';

	const auto queryProduction = [](const Tree &tree, const Box &query) {
		std::uint64_t hits = 0;
		tree.query(query, [&](const Tree::Leaf &) {
			++hits;
			return true;
		});
		return hits;
	};

	const auto queryHeap = [&](const Box &query) {
		return queryProduction(heapTree, query);
	};
	const auto queryPacked = [&](const Box &query) {
		return queryProduction(packedTree, query);
	};
	const auto queryModelPacked = [&](const Box &query) {
		return traverseDiagnosticTree<true>(packedRoot, query);
	};
	const auto queryModelShuffled = [&](const Box &query) {
		return traverseDiagnosticTree<true>(shuffledRoot, query);
	};
	const auto queryModelHeap = [&](const Box &query) {
		return traverseDiagnosticTree<true>(heapRoot, query);
	};
	const auto queryPackedWithoutBounds = [&](const Box &query) {
		return traverseDiagnosticTree<false>(packedRoot, query);
	};
	const auto queryShuffledWithoutBounds = [&](const Box &query) {
		return traverseDiagnosticTree<false>(shuffledRoot, query);
	};
	const auto queryHeapWithoutBounds = [&](const Box &query) {
		return traverseDiagnosticTree<false>(heapRoot, query);
	};
	const auto queryLinear = [&](const Box &query) {
		std::uint64_t hits = 0;
		for (const auto &box : linearBounds)
		{
			hits += box.overlaps(query);
		}
		return hits;
	};

	std::vector<DiagnosticCase> cases;
	cases.emplace_back("diagnostic_production_heap_leaves", queryHeap);
	cases.emplace_back("diagnostic_production_packed_leaves", queryPacked);
	cases.emplace_back("diagnostic_model_packed", queryModelPacked);
	cases.emplace_back("diagnostic_model_shuffled", queryModelShuffled);
	cases.emplace_back("diagnostic_model_heap", queryModelHeap);
	cases.emplace_back("diagnostic_model_packed_no_aabb", queryPackedWithoutBounds);
	cases.emplace_back("diagnostic_model_shuffled_no_aabb", queryShuffledWithoutBounds);
	cases.emplace_back("diagnostic_model_heap_no_aabb", queryHeapWithoutBounds);
	cases.emplace_back("diagnostic_linear_aabb", queryLinear);
	measureDiagnosticCases(cases, LeafCount);
}
