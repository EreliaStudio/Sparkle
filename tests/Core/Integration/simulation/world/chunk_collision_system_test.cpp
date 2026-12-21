#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

#include "base/exception.hpp"
#include "container/json/object.hpp"
#include "geometry/primitive_mesh.hpp"
#include "runtime/update_context.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/entity3d.hpp"
#include "simulation/physics/physics_component3d.hpp"
#include "simulation/physics/physics_system3d.hpp"
#include "simulation/simulation.hpp"
#include "simulation/transform3d.hpp"
#include "simulation/voxel/definition.hpp"
#include "simulation/voxel/shape.hpp"
#include "simulation/voxel/volume.hpp"
#include "simulation/world/chunk_collection.hpp"
#include "simulation/world/voxel/chunk.hpp"
#include "simulation/world/voxel/chunk_collision_system.hpp"
#include "simulation/world/voxel/chunk_geometry_cache.hpp"
#include "simulation/world/voxel/chunk_mesher.hpp"

#include "../../../../Common/collision/capsule_terrain_fixture.hpp"
#include "../../../../Common/collision/mesh_fixtures.hpp"

namespace
{
	using namespace std::chrono_literals;

	using Chunk = spk::World::Voxel::Chunk<4, 4, 4>;
	using Collection = spk::World::ChunkCollection<Chunk>;
	using Coordinate = spk::World::ChunkCoordinate;
	using Registry = spk::Voxel::Definition::Registry;
	using Cache = Chunk::GeometryCache;
	using CollisionSystem = Chunk::CollisionSystem;

	[[nodiscard]] Registry makeRegistry()
	{
		spk::Voxel::Shape::Builder shapeBuilder;
		shapeBuilder.addFromJSON(spk::JSON::Value::loadFromFile(std::filesystem::path(SPARKLE_VOXEL_SHAPES_DIR) / "cube.json"));
		const auto cube = shapeBuilder.build();
		Registry::Builder builder;
		builder.add(1, spk::Voxel::Definition(cube, {{"side", {"stone", 1.0f}}, {"top", {"stone", 1.0f}}, {"bottom", {"stone", 1.0f}}}));
		return builder.build();
	}

	[[nodiscard]] bool isFloor(const spk::Vector3UInt &position)
	{
		return position.y == 0;
	}

	// Full-height wall in the middle of the chunk, away from every boundary.
	[[nodiscard]] bool isFloorWithMiddleWall(const spk::Vector3UInt &position)
	{
		return position.y == 0 || (position.x == 2 && (position.y == 1 || position.y == 2));
	}

	// Wall against the positive X boundary of the chunk.
	[[nodiscard]] bool isFloorWithFarBoundaryWall(const spk::Vector3UInt &position)
	{
		return position.y == 0 || (position.x == 3 && (position.y == 1 || position.y == 2));
	}

	// Wall against the negative X boundary of the chunk.
	[[nodiscard]] bool isFloorWithNearBoundaryWall(const spk::Vector3UInt &position)
	{
		return position.y == 0 || (position.x == 0 && (position.y == 1 || position.y == 2));
	}

	[[nodiscard]] spk::Voxel::Volume makeVolume(const Registry &registry, const std::function<bool(const spk::Vector3UInt &)> &solid)
	{
		spk::Voxel::Volume::Builder builder({4, 4, 4});
		builder.bind(registry);
		for (std::uint32_t z = 0; z < 4; ++z)
		{
			for (std::uint32_t y = 0; y < 4; ++y)
			{
				for (std::uint32_t x = 0; x < 4; ++x)
				{
					if (solid({x, y, z}))
					{
						builder.set({x, y, z}, 1);
					}
				}
			}
		}
		return builder.build();
	}

	[[nodiscard]] Chunk makeChunk(const Registry &registry, const std::function<bool(const spk::Vector3UInt &)> &solid)
	{
		Chunk chunk;
		chunk.setVolume(makeVolume(registry, solid));
		return chunk;
	}

	[[nodiscard]] Chunk makeFloor(const Registry &registry)
	{
		return makeChunk(registry, isFloor);
	}

	[[nodiscard]] std::size_t referenceCollisionTriangles(const Collection &collection, const Registry &registry, const Coordinate &coordinate)
	{
		Chunk::Mesher mesher(collection, coordinate);
		return mesher.bake(collection.at(coordinate).volume(), registry).depthMesh().indexCount() / 3;
	}

	template <typename TCollection>
	[[nodiscard]] spk::MeshCollider *colliderAt(TCollection &collection, const Coordinate &coordinate)
	{
		for (auto &[key, entry] : collection)
		{
			if (key == coordinate)
			{
				return entry.entity().template getComponent<spk::MeshCollider>();
			}
		}
		return nullptr;
	}

	void tick(spk::Simulation &engine, std::chrono::steady_clock::duration elapsed = 1ms)
	{
		spk::UpdateContext context{.time = elapsed, .deltaTime = 1ms};
		engine.updateState(context);
	}

	TEST(ChunkCollisionSystemTest, BindsExistingChunksOnTheFirstUpdate)
	{
		const auto registry = makeRegistry();
		spk::Simulation engine;
		Collection chunks;
		chunks.attach(engine);
		chunks.addChunk({0, 0, 0}, makeFloor(registry));
		chunks.addChunk({1, 0, 0}, makeChunk(registry, isFloorWithMiddleWall));
		auto geometry = std::make_shared<Cache>(chunks, registry);
		auto &system = engine.addSystem<CollisionSystem>();
		system.bind(chunks, geometry);

		EXPECT_TRUE(system.isBound());
		EXPECT_EQ(system.collection(), &chunks);
		EXPECT_EQ(colliderAt(chunks, {0, 0, 0}), nullptr);
		EXPECT_EQ(colliderAt(chunks, {1, 0, 0}), nullptr);

		tick(engine);

		for (const Coordinate coordinate : {Coordinate{0, 0, 0}, Coordinate{1, 0, 0}})
		{
			auto *collider = colliderAt(chunks, coordinate);
			ASSERT_NE(collider, nullptr);
			ASSERT_TRUE(collider->hasGeometry());
			EXPECT_EQ(collider->mesh().indexCount() / 3, referenceCollisionTriangles(chunks, registry, coordinate));
			EXPECT_TRUE((collider->groupMask() & spk::PhysicsComponent3D::PhysicsMask).any());
			const auto &bounds = collider->boundingBox();
			EXPECT_NEAR(bounds.minimum.x, static_cast<float>(coordinate.x * 4), 1e-4f);
			EXPECT_NEAR(bounds.maximum.x, static_cast<float>(coordinate.x * 4 + 4), 1e-4f);
			EXPECT_NEAR(bounds.minimum.y, 0.0f, 1e-4f);
			// The floor chunk tops out at y=1, the wall chunk at y=3.
			EXPECT_NEAR(bounds.maximum.y, coordinate.x == 0 ? 1.0f : 3.0f, 1e-4f);
		}
		EXPECT_EQ(system.lastStatistics().chunks, 2u);
		EXPECT_EQ(system.lastStatistics().voxels, 2u * 4u * 4u * 4u);
		EXPECT_EQ(
			system.lastStatistics().collisionTriangles,
			referenceCollisionTriangles(chunks, registry, {0, 0, 0}) + referenceCollisionTriangles(chunks, registry, {1, 0, 0}));
		ASSERT_NE(geometry->find({1, 0, 0}), nullptr);
		EXPECT_EQ(geometry->find({1, 0, 0})->depthMesh().indexCount(), colliderAt(chunks, {1, 0, 0})->mesh().indexCount());

		// A chunk published after bind becomes solid on the next engine update.
		chunks.addChunk({2, 0, 0}, makeFloor(registry));
		EXPECT_EQ(colliderAt(chunks, {2, 0, 0}), nullptr);
		tick(engine);
		ASSERT_NE(colliderAt(chunks, {2, 0, 0}), nullptr);
		EXPECT_EQ(colliderAt(chunks, {2, 0, 0})->mesh().indexCount() / 3, referenceCollisionTriangles(chunks, registry, {2, 0, 0}));
		EXPECT_EQ(system.lastStatistics().chunks, 2u);
	}

	TEST(ChunkCollisionSystemTest, CacheAndCellQueriesNeedNoCollider)
	{
		const auto registry = makeRegistry();
		spk::Simulation engine;
		Collection chunks;
		chunks.attach(engine);
		chunks.addChunk({0, 0, 0}, makeFloor(registry));
		auto geometry = std::make_shared<Cache>(chunks, registry);

		// Baking, sharing and engine updates create no collision geometry as
		// long as Chunk::CollisionSystem is not registered.
		EXPECT_EQ(geometry->synchronize(), 1u);
		ASSERT_NE(geometry->find({0, 0, 0}), nullptr);
		tick(engine);
		for (const auto &[coordinate, entry] : chunks)
		{
			(void)coordinate;
			EXPECT_EQ(entry.entity().getComponent<spk::MeshCollider>(), nullptr);
		}

		// Cell questions read the stored volume directly.
		const Chunk &chunk = chunks.at({0, 0, 0});
		EXPECT_EQ(chunk.volume().idAt({1, 0, 1}), 1u);
		EXPECT_EQ(chunk.volume().idAt({1, 1, 1}), 0u);
	}

	TEST(ChunkCollisionSystemTest, RebindsEditedChunkAndItsLoadedFaceNeighbors)
	{
		const auto registry = makeRegistry();
		spk::Simulation engine;
		Collection chunks;
		chunks.attach(engine);
		chunks.addChunk({0, 0, 0}, makeFloor(registry));
		chunks.addChunk({1, 0, 0}, makeFloor(registry));
		// The far chunk carries a wall against the boundary shared with the
		// edited middle chunk, so its collider must change when that wall appears.
		chunks.addChunk({2, 0, 0}, makeChunk(registry, isFloorWithNearBoundaryWall));
		auto geometry = std::make_shared<Cache>(chunks, registry);
		auto &system = engine.addSystem<CollisionSystem>();
		system.bind(chunks, geometry);
		tick(engine);

		const std::vector<Coordinate> coordinates{{0, 0, 0}, {1, 0, 0}, {2, 0, 0}};
		std::vector<int> editions(coordinates.size(), 0);
		std::vector<spk::Collider::OnEditionContract> contracts;
		for (std::size_t index = 0; index < coordinates.size(); ++index)
		{
			auto *collider = colliderAt(chunks, coordinates[index]);
			ASSERT_NE(collider, nullptr);
			contracts.push_back(collider->subscribeToEdition([&editions, index](const spk::Collider &) {
				++editions[index];
			}));
		}
		const std::size_t farChunkBefore = colliderAt(chunks, {2, 0, 0})->mesh().indexCount() / 3;

		chunks.at({1, 0, 0}).setVolume(makeVolume(registry, isFloorWithFarBoundaryWall));
		// The edited chunk and its six face neighbors are marked, loaded or not.
		EXPECT_EQ(geometry->pendingChunks(), 7u);
		tick(engine);

		EXPECT_EQ(geometry->pendingChunks(), 0u);
		EXPECT_EQ(geometry->lastStatistics().chunks, 3u);
		EXPECT_EQ(system.lastStatistics().chunks, 3u);
		for (std::size_t index = 0; index < coordinates.size(); ++index)
		{
			EXPECT_EQ(editions[index], 1) << "chunk " << index;
			auto *collider = colliderAt(chunks, coordinates[index]);
			ASSERT_NE(collider, nullptr);
			EXPECT_EQ(collider->mesh().indexCount() / 3, referenceCollisionTriangles(chunks, registry, coordinates[index]));
		}
		// The new wall touches the boundary shared with chunk {2,0,0}: that
		// neighbor's boundary faces are now occluded and disappear.
		EXPECT_LT(colliderAt(chunks, {2, 0, 0})->mesh().indexCount() / 3, farChunkBefore);
	}

	TEST(ChunkCollisionSystemTest, RemovingChunkDestroysItsColliderAndRefreshesNeighbors)
	{
		const auto registry = makeRegistry();
		spk::Simulation engine;
		Collection chunks;
		chunks.attach(engine);
		chunks.addChunk({0, 0, 0}, makeFloor(registry));
		chunks.addChunk({1, 0, 0}, makeChunk(registry, isFloorWithNearBoundaryWall));
		auto geometry = std::make_shared<Cache>(chunks, registry);
		auto &system = engine.addSystem<CollisionSystem>();
		system.bind(chunks, geometry);
		tick(engine);

		auto *neighbor = colliderAt(chunks, {0, 0, 0});
		ASSERT_NE(neighbor, nullptr);
		const std::size_t occluded = neighbor->mesh().indexCount() / 3;
		ASSERT_TRUE(chunks.removeChunk({1, 0, 0}));

		tick(engine);

		EXPECT_EQ(chunks.size(), 1u);
		EXPECT_EQ(colliderAt(chunks, {1, 0, 0}), nullptr);
		EXPECT_EQ(geometry->find({1, 0, 0}), nullptr);
		EXPECT_EQ(geometry->lastStatistics().chunks, 1u);
		EXPECT_EQ(system.lastStatistics().chunks, 1u);
		neighbor = colliderAt(chunks, {0, 0, 0});
		ASSERT_NE(neighbor, nullptr);
		const std::size_t exposed = neighbor->mesh().indexCount() / 3;
		EXPECT_GT(exposed, occluded);
		EXPECT_EQ(exposed, referenceCollisionTriangles(chunks, registry, {0, 0, 0}));
	}

	TEST(ChunkCollisionSystemTest, SharedCacheBakesEachDirtyChunkNeighborhoodOnce)
	{
		const auto registry = makeRegistry();
		spk::Simulation engine;
		Collection chunks;
		chunks.attach(engine);
		for (std::int32_t x = 0; x < 3; ++x)
		{
			for (std::int32_t z = 0; z < 3; ++z)
			{
				chunks.addChunk({x, 0, z}, makeFloor(registry));
			}
		}
		auto geometry = std::make_shared<Cache>(chunks, registry);
		EXPECT_GT(geometry->pendingChunks(), 0u);
		auto &system = engine.addSystem<CollisionSystem>();
		system.bind(chunks, geometry);
		tick(engine);
		EXPECT_EQ(geometry->lastStatistics().chunks, 9u);
		EXPECT_EQ(system.lastStatistics().chunks, 9u);
		EXPECT_EQ(geometry->pendingChunks(), 0u);

		// Without pending work synchronize() keeps the previous statistics.
		EXPECT_EQ(geometry->synchronize(), 0u);
		EXPECT_EQ(geometry->lastStatistics().chunks, 9u);

		// Editing the center chunk dirties it and its four loaded X/Z neighbors.
		chunks.at({1, 0, 1}).setVolume(makeVolume(registry, isFloor));
		EXPECT_EQ(geometry->pendingChunks(), 7u);
		tick(engine);
		EXPECT_EQ(geometry->lastStatistics().chunks, 5u);
		EXPECT_EQ(system.lastStatistics().chunks, 5u);

		// Removing it drops its cached geometry and refreshes the four neighbors.
		ASSERT_TRUE(chunks.removeChunk({1, 0, 1}));
		tick(engine);
		EXPECT_EQ(geometry->lastStatistics().chunks, 4u);
		EXPECT_EQ(system.lastStatistics().chunks, 4u);
		EXPECT_EQ(geometry->find({1, 0, 1}), nullptr);
		EXPECT_EQ(colliderAt(chunks, {1, 0, 1}), nullptr);
		for (const auto &[coordinate, entry] : chunks)
		{
			auto *collider = entry.entity().getComponent<spk::MeshCollider>();
			ASSERT_NE(collider, nullptr);
			const spk::Voxel::Geometry *cached = geometry->find(coordinate);
			ASSERT_NE(cached, nullptr);
			EXPECT_EQ(collider->mesh().indexCount(), cached->depthMesh().indexCount());
		}
	}

	TEST(ChunkCollisionSystemTest, CallerSuppliedColliderIsReboundAndRetainedOnUnbind)
	{
		const auto registry = makeRegistry();
		spk::Simulation engine;
		Collection chunks;
		chunks.attach(engine);
		chunks.addChunk({0, 0, 0}, makeFloor(registry));
		chunks.addChunk({1, 0, 0}, makeChunk(registry, isFloorWithMiddleWall));
		spk::MeshCollider *supplied = nullptr;
		for (auto &[coordinate, entry] : chunks)
		{
			if (coordinate == Coordinate{0, 0, 0})
			{
				supplied = &entry.entity().addComponent<spk::MeshCollider>("Custom chunk collider");
				supplied->bind(spk::Geometry::Primitives::box({}, {1, 1, 1}));
				supplied->setGroupMask({});
			}
		}
		ASSERT_NE(supplied, nullptr);
		auto geometry = std::make_shared<Cache>(chunks, registry);
		auto &system = engine.addSystem<CollisionSystem>();
		system.bind(chunks, geometry);
		tick(engine);

		EXPECT_EQ(colliderAt(chunks, {0, 0, 0}), supplied);
		EXPECT_EQ(supplied->mesh().indexCount() / 3, referenceCollisionTriangles(chunks, registry, {0, 0, 0}));
		EXPECT_TRUE((supplied->groupMask() & spk::PhysicsComponent3D::PhysicsMask).any());
		ASSERT_NE(colliderAt(chunks, {1, 0, 0}), nullptr);

		engine.removeSystem(system);

		// The caller-supplied collider survives with its last binding; the
		// collider created by the system is removed again.
		EXPECT_EQ(colliderAt(chunks, {0, 0, 0}), supplied);
		EXPECT_TRUE(supplied->hasGeometry());
		EXPECT_EQ(colliderAt(chunks, {1, 0, 0}), nullptr);

		// The cache outlives the system and serves a new binding.
		EXPECT_TRUE(geometry->isBound());
		auto &replacement = engine.addSystem<CollisionSystem>();
		replacement.bind(chunks, geometry);
		tick(engine);
		EXPECT_EQ(replacement.lastStatistics().chunks, 2u);
		EXPECT_NE(colliderAt(chunks, {1, 0, 0}), nullptr);
	}

	TEST(ChunkCollisionSystemTest, BindRejectsInvalidConfiguration)
	{
		const auto registry = makeRegistry();
		Collection chunks;
		auto geometry = std::make_shared<Cache>(chunks, registry);

		CollisionSystem detached;
		EXPECT_THROW(detached.bind(chunks, geometry), spk::Exception);
		EXPECT_FALSE(detached.isBound());

		spk::Simulation engine;
		auto &system = engine.addSystem<CollisionSystem>();
		EXPECT_THROW(system.bind(chunks, geometry), spk::Exception);
		chunks.attach(engine);
		EXPECT_THROW(system.bind(chunks, nullptr), spk::Exception);
		EXPECT_FALSE(system.isBound());

		Collection other;
		other.attach(engine);
		auto otherGeometry = std::make_shared<Cache>(other, registry);
		EXPECT_THROW(system.bind(chunks, otherGeometry), spk::Exception);

		system.bind(chunks, geometry);
		EXPECT_THROW(system.bind(chunks, geometry), spk::Exception);
		EXPECT_TRUE(system.isBound());
	}

	TEST(ChunkCollisionSystemTest, DestroyingCollectionReleasesCacheAndSystem)
	{
		const auto registry = makeRegistry();
		spk::Simulation engine;
		auto chunks = std::make_unique<Collection>();
		chunks->attach(engine);
		chunks->addChunk({0, 0, 0}, makeFloor(registry));
		auto geometry = std::make_shared<Cache>(*chunks, registry);
		auto &system = engine.addSystem<CollisionSystem>();
		system.bind(*chunks, geometry);
		tick(engine);
		ASSERT_TRUE(system.isBound());
		ASSERT_NE(colliderAt(*chunks, {0, 0, 0}), nullptr);

		chunks.reset();

		EXPECT_FALSE(system.isBound());
		EXPECT_FALSE(geometry->isBound());
		EXPECT_EQ(geometry->pendingChunks(), 0u);
		EXPECT_EQ(geometry->synchronize(), 0u);
		tick(engine);
		EXPECT_EQ(system.lastStatistics().chunks, 1u);
	}

	TEST(ChunkCollisionSystemTest, DestroyingEngineReleasesSystemButCacheStaysReusable)
	{
		const auto registry = makeRegistry();
		Collection chunks;
		chunks.addChunk({0, 0, 0}, makeFloor(registry));
		auto geometry = std::make_shared<Cache>(chunks, registry);
		ASSERT_TRUE(geometry->isBound());

		{
			spk::Simulation engine;
			chunks.attach(engine);
			auto &system = engine.addSystem<CollisionSystem>();
			system.bind(chunks, geometry);
			tick(engine);
			ASSERT_NE(colliderAt(chunks, {0, 0, 0}), nullptr);
		}

		// The collection outlived the engine: its root was detached, and the
		// system removed its owned colliders from the chunk entities.
		EXPECT_EQ(colliderAt(chunks, {0, 0, 0}), nullptr);
		EXPECT_TRUE(geometry->isBound());
		EXPECT_EQ(chunks.engine(), nullptr);
		EXPECT_NE(geometry->find({0, 0, 0}), nullptr);

		spk::Simulation replacement;
		chunks.attach(replacement);
		auto &system = replacement.addSystem<CollisionSystem>();
		system.bind(chunks, geometry);
		tick(replacement);
		EXPECT_NE(colliderAt(chunks, {0, 0, 0}), nullptr);
		EXPECT_EQ(system.lastStatistics().chunks, 1u);
	}

	TEST(ChunkCollisionSystemTest, CapsuleLandsAndWalksAcrossChunksBoundByCollisionSystem)
	{
		using namespace sparkle_test::capsule_terrain;
		using TerrainChunk = sparkle_test::capsule_terrain::Chunk;

		spk::Simulation engine;
		Terrain terrain;
		terrain.chunks.attach(engine);
		terrain.add({0, 0, 0}, Layout::Flat);
		terrain.add({1, 0, 0}, Layout::Flat);
		auto geometry = std::make_shared<TerrainChunk::GeometryCache>(terrain.chunks, terrain.registry);
		auto &collision = engine.addSystem<TerrainChunk::CollisionSystem>();
		collision.bind(terrain.chunks, geometry);
		engine.addSystem<spk::PhysicsSystem3D>();

		spk::Entity3D player{"capsule"};
		spk::MeshCollider &collider = sparkle_test::collision::addPhysicalMesh(player, sparkle_test::collision::Capsule{});
		spk::PhysicsComponent3D &body = player.addComponent<spk::PhysicsComponent3D>();
		collider.bind(sparkle_test::collision::Capsule{{}, 0.35f, 0.6f});
		player.transform().place({6.5f, 2.1f, 2.5f});
		engine.addEntity(&player);
		body.setGravityEnabled(true);

		constexpr auto Delta = 50ms;
		std::chrono::milliseconds elapsed{0};
		const auto advance = [&]() {
			elapsed += Delta;
			spk::UpdateContext context{.time = elapsed, .deltaTime = Delta};
			engine.updateState(context);
		};

		// First update binds both chunk colliders before the physics system runs.
		advance();
		ASSERT_NE(colliderAt(terrain.chunks, {0, 0, 0}), nullptr);
		ASSERT_NE(colliderAt(terrain.chunks, {1, 0, 0}), nullptr);
		for (int index = 0; index < 40 && !body.isGrounded(); ++index)
		{
			advance();
		}
		ASSERT_TRUE(body.isGrounded());
		EXPECT_NEAR(player.transform().position().y, 1.95f, 1e-3f);
		EXPECT_EQ(body.grounded().support(), colliderAt(terrain.chunks, {0, 0, 0}));

		// Walking across the chunk seam lands on the second chunk's collider.
		body.setVelocity({4.0f, 0.0f, 0.0f});
		for (int index = 0; index < 20; ++index)
		{
			advance();
		}
		EXPECT_NEAR(player.transform().position().x, 10.5f, 2e-3f);
		EXPECT_NEAR(player.transform().position().y, 1.95f, 1e-3f);
		EXPECT_TRUE(body.isGrounded());
		EXPECT_EQ(body.grounded().support(), colliderAt(terrain.chunks, {1, 0, 0}));
	}
}
