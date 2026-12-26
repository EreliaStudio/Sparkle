#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "../../../../tests/common/collision/mesh_fixtures.hpp"
#include "core/geometry/bvh.hpp"
#include "core/geometry/geometric_mesh.hpp"
#include "core/geometry/mesh_bvh.hpp"
#include "engine/collision/collider.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/collision/mesh_intersection.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"

namespace
{
	struct AllocationCounters
	{
		std::size_t live = 0;
		std::size_t peak = 0;
		std::size_t allocations = 0;
		std::size_t frees = 0;
		std::size_t allocatedBytes = 0;
		std::size_t freedBytes = 0;
		bool enabled = false;
	};

	// The benchmark is single-threaded. All tracked allocations are released
	// on that same thread. Normal allocations are not included in the counters.
	constinit thread_local AllocationCounters counters;

	struct alignas(std::max_align_t) AllocationHeader
	{
		void *base;
		std::size_t requested;
		bool tracked;
	};

	void *allocate(std::size_t requested, std::size_t alignment)
	{
		alignment = (std::max)(alignment, alignof(AllocationHeader));
		const auto size = (std::max)(requested, std::size_t{1});
		const auto limit = (std::numeric_limits<std::size_t>::max)();
		if (size > limit - sizeof(AllocationHeader) || alignment - 1 > limit - sizeof(AllocationHeader) - size)
		{
			throw std::bad_alloc();
		}
		const auto total = size + sizeof(AllocationHeader) + alignment - 1;
		void *base = nullptr;
		while ((base = std::malloc(total)) == nullptr)
		{
			const auto handler = std::get_new_handler();
			if (handler == nullptr)
			{
				throw std::bad_alloc();
			}
			handler();
		}
		void *address = static_cast<std::byte *>(base) + sizeof(AllocationHeader);
		auto space = total - sizeof(AllocationHeader);
		void *aligned = std::align(alignment, size, address, space);
		if (aligned == nullptr)
		{
			std::free(base);
			throw std::bad_alloc();
		}
		auto *header = reinterpret_cast<AllocationHeader *>(static_cast<std::byte *>(aligned) - sizeof(AllocationHeader));
		std::construct_at(header, AllocationHeader{base, requested, counters.enabled});
		if (header->tracked)
		{
			++counters.allocations;
			counters.allocatedBytes += requested;
			counters.live += requested;
			counters.peak = (std::max)(counters.peak, counters.live);
		}
		return aligned;
	}

	void release(void *address) noexcept
	{
		if (address == nullptr)
		{
			return;
		}
		auto *header = reinterpret_cast<AllocationHeader *>(static_cast<std::byte *>(address) - sizeof(AllocationHeader));
		if (header->tracked)
		{
			++counters.frees;
			counters.freedBytes += header->requested;
			counters.live -= header->requested;
		}
		std::free(header->base);
	}

	class Tracking
	{
	public:
		Tracking()
		{
			counters.peak = counters.live;
			counters.allocations = 0;
			counters.frees = 0;
			counters.allocatedBytes = 0;
			counters.freedBytes = 0;
			counters.enabled = true;
		}

		~Tracking()
		{
			counters.enabled = false;
		}
	};
}

// Global replacement is isolated in SparkleBVHMemoryBenchmark. Never link it
// into the normal Core tests or the latency benchmark.
void *operator new(std::size_t size)
{
	return allocate(size, alignof(std::max_align_t));
}

void *operator new[](std::size_t size)
{
	return allocate(size, alignof(std::max_align_t));
}

void *operator new(std::size_t size, std::align_val_t alignment)
{
	return allocate(size, static_cast<std::size_t>(alignment));
}

void *operator new[](std::size_t size, std::align_val_t alignment)
{
	return allocate(size, static_cast<std::size_t>(alignment));
}

void operator delete(void *address) noexcept
{
	release(address);
}

void operator delete[](void *address) noexcept
{
	release(address);
}

void operator delete(void *address, std::size_t) noexcept
{
	release(address);
}

void operator delete[](void *address, std::size_t) noexcept
{
	release(address);
}

void operator delete(void *address, std::align_val_t) noexcept
{
	release(address);
}

void operator delete[](void *address, std::align_val_t) noexcept
{
	release(address);
}

void operator delete(void *address, std::size_t, std::align_val_t) noexcept
{
	release(address);
}

void operator delete[](void *address, std::size_t, std::align_val_t) noexcept
{
	release(address);
}

void *operator new(std::size_t size, const std::nothrow_t &) noexcept
{
	try
	{
		return ::operator new(size);
	} catch (...)
	{
		return nullptr;
	}
}

void *operator new[](std::size_t size, const std::nothrow_t &) noexcept
{
	try
	{
		return ::operator new[](size);
	} catch (...)
	{
		return nullptr;
	}
}

void *operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	try
	{
		return ::operator new(size, alignment);
	} catch (...)
	{
		return nullptr;
	}
}

void *operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	try
	{
		return ::operator new[](size, alignment);
	} catch (...)
	{
		return nullptr;
	}
}

void operator delete(void *address, const std::nothrow_t &) noexcept
{
	release(address);
}

void operator delete[](void *address, const std::nothrow_t &) noexcept
{
	release(address);
}

void operator delete(void *address, std::align_val_t, const std::nothrow_t &) noexcept
{
	release(address);
}

void operator delete[](void *address, std::align_val_t, const std::nothrow_t &) noexcept
{
	release(address);
}

namespace
{
	using Tree = spk::Geometry::BVH::Instance;
	using Box = spk::Geometry::AxisAlignedBox;
	using Mask = spk::CategoryMask;

	class Leaf final : public Tree::Leaf
	{
	private:
		Mask _layers = Mask{}.set(3);
		Mask _tags = Mask{}.set(66);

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

		explicit Leaf(const Box &bounds) :
			bounds(bounds)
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

	// Memory usage is diagnostic. Accounting and release invariants remain mandatory.
	template <typename Action>
	void phase(
		const std::string &name,
		std::size_t capacity,
		std::size_t liveLeaves,
		std::size_t operations,
		Action &&action)
	{
		const auto before = counters.live;
		{
			Tracking tracking;
			action();
		}
		const auto result = counters;
		std::cout << "[BVH memory] " << name
				  << " | scenario=" << ::testing::UnitTest::GetInstance()->current_test_info()->name()
				  << " | leaves=" << capacity << " | indexed_leaves=" << liveLeaves << " | operations=" << operations
				  << " | allocation_count=" << result.allocations << " | deallocation_count=" << result.frees
				  << " | allocated_bytes=" << result.allocatedBytes << " | freed_bytes=" << result.freedBytes
				  << " | live_bytes_before=" << before << " | live_bytes_after=" << result.live
				  << " | peak_live_bytes=" << result.peak
				  << " | bytes_per_indexed_leaf=" << (liveLeaves == 0 ? 0.0 : static_cast<double>(result.live) / liveLeaves)
				  << " | bvh_object_bytes=" << sizeof(Tree) << " | intrusive_leaf_bytes=" << sizeof(Tree::Leaf)
				  << " | test_leaf_bytes=" << sizeof(Leaf) << '\n';
		EXPECT_EQ(result.live + result.freedBytes, before + result.allocatedBytes);
	}

	void measureMemory(std::size_t count)
	{
		ASSERT_EQ(counters.live, 0u);
		// All externally owned leaves, reference boxes and ordering are prepared
		// before interception starts. The reported heap belongs to the BVH.
		std::vector<std::unique_ptr<Leaf>> leaves;
		leaves.reserve(count);
		std::vector<std::size_t> order(count);
		std::iota(order.begin(), order.end(), std::size_t{0});
		std::mt19937 random(0x5A17B1u);
		std::shuffle(order.begin(), order.end(), random);
		for (std::size_t i = 0; i < count; ++i)
		{
			const spk::Vector3 minimum{static_cast<float>(i % 100) * 2.0f, static_cast<float>((i / 100) % 100) * 2.0f, static_cast<float>(i / 10000) * 2.0f};
			leaves.push_back(std::make_unique<Leaf>(Box{minimum, minimum + spk::Vector3{2.25f, 2.25f, 2.25f}}));
		}
		std::optional<Tree> tree;
		phase("construct", count, 0, 1, [&]() {
			tree.emplace();
		});
		phase("cold_insert", count, count, count, [&]() {
			for (const auto i : order)
			{
				tree->insert(*leaves[i]);
			}
		});
		ASSERT_EQ(tree->size(), count);
		std::size_t hits = 0;
		phase("local_queries", count, count, count, [&]() {
			for (const auto i : order)
			{
				tree->query(leaves[i]->bounds, {Mask{}.set(3), Mask{}.set(66)}, [&](const Tree::Leaf &) {
					++hits;
					return true;
				});
			}
		});
		EXPECT_GE(hits, count);
		phase("unchanged_update", count, count, count, [&]() {
			for (const auto i : order)
			{
				tree->update(*leaves[i]);
			}
		});
		phase("small_moves", count, count, count, [&]() {
			for (const auto i : order)
			{
				const spk::Vector3 delta{0.125f, -0.25f, 0.125f};
				leaves[i]->bounds.minimum += delta;
				leaves[i]->bounds.maximum += delta;
				tree->update(*leaves[i]);
			}
		});
		phase("category_updates", count, count, count, [&]() {
			for (const auto i : order)
			{
				leaves[i]->changeCategories();
			}
		});
		phase("remove_half", count, count / 2, count / 2, [&]() {
			for (std::size_t i = 0; i < count / 2; ++i)
			{
				tree->remove(*leaves[order[i]]);
			}
		});
		EXPECT_EQ(tree->size(), count / 2);
		phase("remove_remaining", count, 0, count / 2, [&]() {
			for (std::size_t i = count / 2; i < count; ++i)
			{
				tree->remove(*leaves[order[i]]);
			}
		});
		EXPECT_TRUE(tree->empty());
		phase("recycled_insert", count, count, count, [&]() {
			for (const auto i : order)
			{
				tree->insert(*leaves[i]);
			}
		});
		EXPECT_EQ(tree->size(), count);
		phase("destroy_tree", count, 0, 1, [&]() {
			tree.reset();
		});
		EXPECT_EQ(counters.live, 0u);
	}
}

TEST(BVHMemoryBenchmark, AllocationTrackerHandlesNormalAndAlignedAllocations)
{
	ASSERT_EQ(counters.live, 0u);
	{
		Tracking tracking;
		void *normal = ::operator new(37);
		void *aligned = ::operator new(93, std::align_val_t{64});
		::operator delete(normal);
		::operator delete(aligned, std::align_val_t{64});
	}
	EXPECT_EQ(counters.allocations, 2u);
	EXPECT_EQ(counters.frees, 2u);
	EXPECT_EQ(counters.allocatedBytes, 130u);
	EXPECT_EQ(counters.peak, 130u);
	EXPECT_EQ(counters.live, 0u);
}

TEST(BVHMemoryBenchmark, Grid1000)
{
	measureMemory(1000);
}

TEST(BVHMemoryBenchmark, Grid10000)
{
	measureMemory(10000);
}

TEST(BVHMemoryBenchmark, Grid100000)
{
	measureMemory(100000);
}

namespace
{
	class LifecycleCollider final : public spk::Collider
	{
	private:
		Box _bounds{{0, 0, 0}, {1, 1, 1}};

	public:
		[[nodiscard]] Box _computeBoundingBox() const override
		{
			return _bounds;
		}
	};
}

TEST(ColliderLifecycleMemoryBenchmark, ContextLifecycleAndQueryMemory)
{
	spk::Simulation engine;
	const auto collidersService = spk::services(&engine)->colliders;
	spk::Entity3D parent("parent");
	constexpr std::size_t count = 512;
	std::vector<std::unique_ptr<spk::Entity3D>> entities;
	entities.reserve(count);
	for (std::size_t i = 0; i < count; ++i)
	{
		auto entity = std::make_unique<spk::Entity3D>("child", &parent);
		entity->addComponent<LifecycleCollider>();
		entities.push_back(std::move(entity));
	}
	{
		Tracking tracking;
		engine.addEntity(&parent);
	}
	EXPECT_EQ(collidersService->count(), count);
	// Report ECS, contact and BVH memory together without fixed usage ceilings.
	std::cout << "[Collider lifecycle memory] registration | allocations=" << counters.allocations << " | peak=" << counters.peak << '\n';
	std::size_t hits = 0;
	{
		Tracking tracking;
		collidersService->query({{0, 0, 0}, {1, 1, 1}}, [&](const spk::Collider &) {
			++hits;
			return true;
		});
	}
	EXPECT_EQ(hits, count);
	std::cout << "[Collider lifecycle memory] query | allocations=" << counters.allocations << " | peak=" << counters.peak << '\n';
	{
		Tracking tracking;
		engine.removeEntity(&parent);
	}
	EXPECT_EQ(collidersService->count(), 0u);
	std::cout << "[Collider lifecycle memory] removal | allocations=" << counters.allocations << " | peak=" << counters.peak << '\n';
}

TEST(BVHMemoryBenchmark, MeshBVHStorageAndSharedLifetime)
{
	using Index = spk::Geometry::MeshBVH;
	for (const std::size_t count : {8u, 32u, 64u, 4096u, 100000u})
	{
		spk::Geometry::Mesh::Builder geometryBuilder;
		geometryBuilder.reserve(count * 3, count * 3);
		for (std::size_t i = 0; i < count; ++i)
		{
			const float x = static_cast<float>(i % 512) * 2;
			const float y = static_cast<float>(i / 512) * 2;
			const auto a = geometryBuilder.addVertex({x, y, 0});
			const auto b = geometryBuilder.addVertex({x + 1, y, 0});
			const auto c = geometryBuilder.addVertex({x, y + 1, 0});
			geometryBuilder.addTriangle(a, b, c);
		}
		const auto geometry = std::move(geometryBuilder).build();
		const Box bounds = geometry.bounds();
		for (const std::size_t capacity : {2u, 4u, 8u, 16u, 32u})
		{
			ASSERT_EQ(counters.live, 0u);
			std::optional<Index> index;
			std::optional<Index> copy;
			{
				Tracking tracking;
				Index::Builder builder;
				builder.setMesh(geometry);
				builder.setTrianglePerLeaf(capacity);
				index.emplace(std::move(builder).build());
			}
			const auto build = counters;
			std::cout << "[MeshBVH memory] triangles=" << count
					  << " capacity=" << capacity << " retained_bytes=" << build.live << " peak_bytes=" << build.peak
					  << " allocations=" << build.allocations << '\n';
			EXPECT_EQ(build.live + build.freedBytes, build.allocatedBytes);
			{
				Tracking tracking;
				copy.emplace(*index);
				index.reset();
			}
			EXPECT_EQ(counters.live, build.live);
			EXPECT_EQ(counters.live + counters.freedBytes, build.live + counters.allocatedBytes);
			std::size_t hits = 0;
			{
				Tracking tracking;
				copy->query(bounds, [&](std::size_t, const Index::Triangle &) {
					++hits;
					return true;
				});
			}
			EXPECT_EQ(hits, count);
			std::cout << "[MeshBVH memory query] allocations=" << counters.allocations << " allocated_bytes=" << counters.allocatedBytes << '\n';
			EXPECT_EQ(counters.live + counters.freedBytes, build.live + counters.allocatedBytes);
			copy.reset();
			EXPECT_EQ(counters.live, 0u);
		}
	}
}

TEST(ShapeCastMemoryBenchmark, QueryAllocationsAndPeakTransientMemory)
{
	spk::Simulation engine;
	const auto shapeCastService = spk::services(&engine)->shapeCast;
	spk::Entity3D target("target");
	sparkle_test::collision::addMesh(target, sparkle_test::collision::Box{});
	target.transform().place({5, 0, 0});
	engine.addEntity(&target);
	spk::MeshCollider source;
	source.bind(sparkle_test::collision::Sphere{});
	const auto &sphere = source.mesh();
	const auto identity = spk::Matrix4x4::identity();
	const spk::ShapeCasting::Point motion{10, 0, 0};
	ASSERT_EQ(shapeCastService->cast(sphere, identity, motion).hits.size(), 1u);
	for (int mode = 0; mode < 3; ++mode)
	{
		const auto before = counters.live;
		std::size_t checksum = 0;
		const auto query = [&] {
			for (int i = 0; i < 1000; ++i)
			{
				if (mode == 0)
				{
					checksum += shapeCastService->cast(sphere, identity, motion).hits.size();
				}
				else if (mode == 1)
				{
					checksum += shapeCastService->all(sphere, identity, motion).hits.size();
				}
				else
				{
					checksum += shapeCastService->any(sphere, identity, motion) == spk::ShapeCastAnyResult::Hit;
				}
			}
		};
		phase("shape_cast_query", 1, 1, 1000, query);
		EXPECT_EQ(checksum, 1000u);
		EXPECT_EQ(counters.live, before);
	}
}

TEST(ShapeCastMemoryBenchmark, SurfaceIntersectionAllocationsAreReleased)
{
	spk::MeshCollider a, b;
	a.bind(sparkle_test::collision::Box{{}, {2, 2, 2}});
	b.bind(sparkle_test::collision::Box{{1.5f, 0, 0}, {2, 2, 2}});
	const auto identity = spk::Matrix4x4::identity();
	ASSERT_TRUE(spk::Geometry::intersects(a.mesh(), identity, b.mesh(), identity));
	const auto before = counters.live;
	std::size_t checksum = 0;
	const auto query = [&] {
		for (int i = 0; i < 1000; ++i)
		{
			checksum += spk::Geometry::intersects(a.mesh(), identity, b.mesh(), identity);
		}
	};
	phase("surface_intersection", 0, 0, 1000, query);
	EXPECT_EQ(checksum, 1000u);
	EXPECT_EQ(counters.live, before);
}

TEST(ShapeCastMemoryBenchmark, PreparedMeshQueryTransientMemory)
{
	spk::Geometry::Mesh::Builder builder;
	for (int i = 0; i < 256; ++i)
	{
		const float x = 3.0f * i;
		const auto a = builder.addVertex({x, 0, -5});
		const auto b = builder.addVertex({x + 1, 0, -5});
		const auto c = builder.addVertex({x, 1, -5});
		builder.addTriangle(a, b, c);
	}
	spk::Simulation engine;
	const auto shapeCastService = spk::services(&engine)->shapeCast;
	spk::Entity3D entity("mesh");
	entity.addComponent<spk::MeshCollider>().bind(std::move(builder).build());
	engine.addEntity(&entity);
	spk::MeshCollider source;
	source.bind(sparkle_test::collision::Sphere{{}, 0.1f});
	ASSERT_EQ(shapeCastService->cast(source.mesh(), spk::Matrix4x4::translation(0.25f, 0.25f, 0), {0, 0, -10}).hits.size(), 1u);
	const auto before = counters.live;
	std::size_t hits = 0;
	const auto query = [&] {
		for (int i = 0; i < 1000; ++i)
		{
			const auto transform = spk::Matrix4x4::translation(3.0f * (i % 256) + 0.25f, 0.25f, 0);
			hits += shapeCastService->cast(source.mesh(), transform, {0, 0, -10}).hits.size();
		}
	};
	phase("prepared_mesh_query", 256, 1, 1000, query);
	EXPECT_EQ(hits, 1000u);
	EXPECT_EQ(counters.live, before);
}
