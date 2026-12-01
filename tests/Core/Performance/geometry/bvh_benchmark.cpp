#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "geometry/bvh.hpp"

namespace spk::Geometry
{
	// Offline inspection only: no instrumentation is executed by production queries.
	struct BVHBenchmarkAccess
	{
		struct Topology
		{
			std::size_t branches = 0;
			std::size_t leaves = 0;
			std::size_t depthSum = 0;
			std::size_t maximumDepth = 0;
			std::size_t maximumImbalance = 0;
			double area = 0.0;
		};

		struct Traversal
		{
			std::uint64_t nodes = 0;
			std::uint64_t branches = 0;
			std::uint64_t leaves = 0;
			std::uint64_t layerRejected = 0;
			std::uint64_t tagRejected = 0;
			std::uint64_t boundsRejected = 0;
			std::uint64_t hits = 0;
		};

		static void inspect(const BVH::Object *object, std::size_t depth, Topology &stats)
		{
			if (object == nullptr)
			{
				return;
			}
			stats.area += object->_indexedBounds.surfaceArea();
			if (object->_height == 0)
			{
				++stats.leaves;
				stats.depthSum += depth;
				stats.maximumDepth = (std::max)(stats.maximumDepth, depth);
				return;
			}
			++stats.branches;
			const auto &branch = static_cast<const BVH::Branch &>(*object);
			const auto a = branch._left->_height;
			const auto b = branch._right->_height;
			stats.maximumImbalance = (std::max)(stats.maximumImbalance, a > b ? a - b : b - a);
			inspect(branch._left, depth + 1, stats);
			inspect(branch._right, depth + 1, stats);
		}

		static void reportTopology(const BVH &tree, const std::string &scenario, const std::string &phase)
		{
			Topology stats;
			inspect(tree._root, 0, stats);
			const double rootArea = tree._root == nullptr ? 0.0 : tree._root->_indexedBounds.surfaceArea();
			const auto freeBranches = tree._branchPool.available();
			EXPECT_EQ(stats.leaves, tree.size());
			EXPECT_EQ(stats.branches, tree._branches.size());
			EXPECT_EQ(stats.maximumDepth, tree.height());
			std::cout << "[BVH topology] " << phase << " | scenario=" << scenario
					  << " | leaves=" << stats.leaves << " | active_branches=" << stats.branches
					  << " | cached_branches=" << freeBranches << " | height=" << tree.height()
					  << " | average_depth=" << (stats.leaves == 0 ? 0.0 : static_cast<double>(stats.depthSum) / stats.leaves)
					  << " | max_child_height_difference=" << stats.maximumImbalance
					  << " | surface_area_ratio=" << (rootArea == 0.0 ? 0.0 : stats.area / rootArea)
					  << " | branch_bytes=" << sizeof(BVH::Branch) << " | lease_bytes=" << sizeof(Pool<BVH::Branch>::Lease)
					  << " | active_lease_capacity=" << tree._branches.capacity() << '\n';
		}

		static bool visit(const BVH::Object *object, const AxisAlignedBox &bounds, const BVH::Filter &filter, bool stop, Traversal &stats)
		{
			if (object == nullptr)
			{
				return true;
			}
			++stats.nodes;
			if (object->_height == 0)
			{
				++stats.leaves;
			}
			else
			{
				++stats.branches;
			}
			if (filter.layers && (object->_layerMask & *filter.layers).none())
			{
				++stats.layerRejected;
				return true;
			}
			if (filter.tags && (object->_tagMask & *filter.tags).none())
			{
				++stats.tagRejected;
				return true;
			}
			if (!object->_indexedBounds.overlaps(bounds))
			{
				++stats.boundsRejected;
				return true;
			}
			if (object->_height == 0)
			{
				++stats.hits;
				return !stop;
			}
			const auto &branch = static_cast<const BVH::Branch &>(*object);
			return visit(branch._left, bounds, filter, stop, stats) && visit(branch._right, bounds, filter, stop, stats);
		}

		static void reportTraversal(
			const BVH &tree,
			const std::string &scenario,
			const std::string &phase,
			const std::vector<AxisAlignedBox> &queries,
			const BVH::Filter &filter,
			bool stop)
		{
			Traversal stats;
			std::size_t samples = 0;
			const auto stride = (std::max)(std::size_t{1}, queries.size() / 64);
			for (std::size_t i = 0; i < queries.size(); i += stride)
			{
				visit(tree._root, queries[i], filter, stop, stats);
				++samples;
			}
			std::cout << "[BVH traversal] " << phase << " | scenario=" << scenario
					  << " | leaves=" << tree.size() << " | sampled_queries=" << samples
					  << " | reference_nodes=" << stats.nodes << " | reference_branches=" << stats.branches
					  << " | reference_leaves=" << stats.leaves << " | layer_rejected=" << stats.layerRejected
					  << " | tag_rejected=" << stats.tagRejected << " | bounds_rejected=" << stats.boundsRejected
					  << " | candidates=" << stats.hits << '\n';
		}
	};
}

namespace
{
	using Tree = spk::Geometry::BVH;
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

		void report(const std::string &name, std::size_t leaves, std::uint64_t hits = 0) const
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
			std::ostringstream raw;
			raw << std::setprecision(12);
			for (const auto &sample : _samples)
			{
				if (raw.tellp() != std::streampos(0))
				{
					raw << ',';
				}
				raw << sample.operations << ':' << sample.nanoseconds;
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
					  << " | candidates=" << hits << " | raw_batches_count_ns=" << raw.str() << '\n';
			::testing::Test::RecordProperty(name + "_operations", std::to_string(operations));
			::testing::Test::RecordProperty(name + "_mean_ns", std::to_string(mean));
			::testing::Test::RecordProperty(name + "_p95_batch_ns", std::to_string(percentile(95)));
			::testing::Test::RecordProperty(name + "_total_ms", std::to_string(totalNs / 1e6));
			::testing::Test::RecordProperty(name + "_candidates", std::to_string(hits));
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
		spk::Geometry::BVHBenchmarkAccess::reportTraversal(tree, scenario(), name, queries, filter, stopAtFirst);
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
		spk::Geometry::BVHBenchmarkAccess::reportTopology(tree, scenario(), "cold_insert");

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
		spk::Geometry::BVHBenchmarkAccess::reportTopology(tree, scenario(), "small_moves");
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
		spk::Geometry::BVHBenchmarkAccess::reportTopology(tree, scenario(), "large_moves");
		for (std::size_t i = 0; i < count; i += (std::max)(std::size_t{1}, count / 16))
		{
			validateQuery(tree, leaves, leaves[i]->bounds, {});
		}

		Measurements categories;
		categories.run(count, [&](std::size_t i) {
			leaves[order[i]]->changeCategories();
		});
		categories.report("category_updates", count);
		spk::Geometry::BVHBenchmarkAccess::reportTopology(tree, scenario(), "category_updates");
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
		spk::Geometry::BVHBenchmarkAccess::reportTopology(tree, scenario(), "streaming_insert");
		validateQuery(tree, leaves, world, {});
		validateQuery(tree, leaves, world, filter);

		Measurements remove;
		remove.run(count, [&](std::size_t i) {
			tree.remove(*leaves[order[i]]);
		});
		remove.report("remove_all", count);
		spk::Geometry::BVHBenchmarkAccess::reportTopology(tree, scenario(), "remove_all");
		ASSERT_TRUE(tree.empty());

		Measurements warmInsert;
		warmInsert.run(count, [&](std::size_t i) {
			tree.insert(*leaves[order[i]]);
		});
		warmInsert.report("recycled_insert", count);
		spk::Geometry::BVHBenchmarkAccess::reportTopology(tree, scenario(), "recycled_insert");
		ASSERT_EQ(tree.size(), count);
		validateQuery(tree, leaves, world, {});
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
	spk::Geometry::BVHBenchmarkAccess::reportTopology(tree, scenario(), "dense_insert");
	const std::vector<Box> queries(32, bounds);
	measureQueries(tree, leaves, "dense_overlaps", queries);
	measureQueries(tree, leaves, "dense_filtered", queries, {Mask{}.set(3), Mask{}.set(66)});
	measureQueries(tree, leaves, "dense_first_overlap", queries, {}, true);
}
