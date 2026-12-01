#include <gtest/gtest.h>

#include <filesystem>
#include <utility>

#include "collision/collision_system.hpp"
#include "container/json/object.hpp"
#include "engine/engine_headless.hpp"
#include "motion/character_motor.hpp"
#include "world/voxel/chunk_geometry_system.hpp"

namespace
{
	using Chunk = spk::World::Voxel::Chunk<2, 2, 2>;
	using Collection = spk::World::ChunkCollection<Chunk>;
	using Status = spk::CollisionSystem::Status;

	spk::Voxel::Definition::Registry definitions()
	{
		spk::Voxel::Shape::Builder shapeBuilder;
		shapeBuilder.addFromJSON(spk::JSON::Value::loadFromFile(std::filesystem::path(SPARKLE_VOXEL_SHAPES_DIR) / "cube.json"));
		const auto shape = shapeBuilder.build();
		spk::Voxel::Definition::SlotMapping slots;
		for (const auto &slot : shape.slots())
		{
			slots.emplace(slot.name, spk::Voxel::Definition::Slot{slot.name});
		}
		spk::Voxel::Definition::Registry::Builder builder;
		builder.add(1, spk::Voxel::Definition(shape, std::move(slots)));
		return builder.build();
	}

	Chunk occupied()
	{
		Chunk chunk;
		spk::Voxel::Volume::Builder builder({2, 2, 2});
		builder.set({0, 0, 0}, 1);
		chunk.setVolume(builder.build());
		return chunk;
	}
}

TEST(ChunkGeometrySystemTest, HeadlessPublicationEditAndUnloadRetainOldView)
{
	spk::EngineHeadless engine;
	Collection collection;
	collection.attach(engine);
	collection.addChunk({0, 0, 0}, occupied());
	auto &geometry = engine.addSystem<Chunk::GeometrySystem>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	geometry.bind(collection, definitions());
	const spk::Geometry::Ray ray({0.25, 1.5, 0.5}, {0, -1, 0}, 1.25);
	EXPECT_EQ(collision.capture().raycast(ray).status, Status::IncompleteCoverage);
	geometry.synchronize();
	const auto old = collision.capture();
	const auto hit = old.raycast(ray);
	ASSERT_EQ(hit.status, Status::Complete);
	ASSERT_TRUE(hit.hit);
	EXPECT_NEAR(hit.hit->intersection.distance, 0.5, 1e-12);
	ASSERT_NE(geometry.tryGet({0, 0, 0}), nullptr);
	const auto revision = geometry.tryGet({0, 0, 0})->revision;

	collection.at({0, 0, 0}).setVolume(spk::Voxel::Volume::Builder({2, 2, 2}).build());
	EXPECT_EQ(geometry.tryGet({0, 0, 0}), nullptr);
	const auto pending = collision.capture().raycast(ray);
	EXPECT_EQ(pending.status, Status::IncompleteCoverage);
	EXPECT_FALSE(pending.hit);
	geometry.synchronize();
	const auto empty = collision.capture().raycast(ray);
	EXPECT_EQ(empty.status, Status::Complete);
	EXPECT_FALSE(empty.hit);
	ASSERT_NE(geometry.tryGet({0, 0, 0}), nullptr);
	EXPECT_GT(geometry.tryGet({0, 0, 0})->revision, revision);
	EXPECT_TRUE(collection.removeChunk({0, 0, 0}));
	EXPECT_EQ(collision.capture().raycast(ray).status, Status::IncompleteCoverage);
	EXPECT_TRUE(old.raycast(ray).hit);
	EXPECT_EQ(old.raycast(ray).status, Status::Complete);
}

TEST(ChunkGeometrySystemTest, SharedProductsAndNeighborInvalidation)
{
	spk::EngineHeadless engine;
	Collection collection;
	collection.attach(engine);
	collection.addChunk({0, 0, 0}, occupied());
	collection.addChunk({1, 0, 0}, occupied());
	auto &geometry = engine.addSystem<Chunk::GeometrySystem>();
	geometry.bind(collection, definitions(), Chunk::GeometrySystem::Products::PhysicalAndVisual);
	geometry.synchronize();
	const auto *publication = geometry.tryGet({0, 0, 0});
	ASSERT_NE(publication, nullptr);
	ASSERT_TRUE(publication->visual);
	EXPECT_EQ(publication->physical.identifier(), publication->visual->depthMesh().identifier());
	EXPECT_EQ(geometry.lastStatistics().sharedMeshes, 2u);
	const auto revision = publication->revision;
	EXPECT_TRUE(collection.removeChunk({1, 0, 0}));
	EXPECT_EQ(geometry.tryGet({0, 0, 0}), nullptr);
	geometry.synchronize();
	ASSERT_NE(geometry.tryGet({0, 0, 0}), nullptr);
	EXPECT_GT(geometry.tryGet({0, 0, 0})->revision, revision);
}

TEST(ChunkGeometrySystemTest, UnknownBoundaryAndExplicitUnbind)
{
	spk::EngineHeadless engine;
	Collection collection;
	collection.attach(engine);
	collection.addChunk({0, 0, 0}, occupied());
	auto &geometry = engine.addSystem<Chunk::GeometrySystem>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	geometry.bind(collection, definitions());
	geometry.synchronize();
	const auto crossing = collision.capture().raycast(spk::Geometry::Ray({0.25, 1.5, 0.5}, {0, 1, 0}, 2));
	EXPECT_EQ(crossing.status, Status::IncompleteCoverage);
	const auto &entry = collection.begin()->second;
	EXPECT_NE(entry.entity().getBehaviour<spk::MeshCollider>(), nullptr);
	geometry.unbind();
	EXPECT_EQ(entry.entity().getBehaviour<spk::MeshCollider>(), nullptr);
	EXPECT_EQ(collision.capture().raycast(spk::Geometry::Ray({0.25, 1.5, 0.5}, {0, 1, 0}, 2)).status, Status::Complete);
}

TEST(ChunkGeometrySystemTest, ExteriorCertificateRetainsPackedVolumeAndRejectsSolidInterior)
{
	spk::EngineHeadless engine;
	Collection collection;
	collection.attach(engine);
	collection.addChunk({0, 0, 0}, occupied());
	auto &geometry = engine.addSystem<Chunk::GeometrySystem>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	geometry.bind(collection, definitions());
	geometry.synchronize();
	const auto old = collision.capture();
	EXPECT_FALSE(old.certifiesExterior({0.5, 0.5, 0.5}));
	EXPECT_TRUE(old.certifiesExterior({0.5, 1.5, 0.5}));
	EXPECT_FALSE(old.certifiesExterior({5, 5, 5}));
	collection.at({0, 0, 0}).setVolume(spk::Voxel::Volume::Builder({2, 2, 2}).build());
	EXPECT_FALSE(collision.capture().certifiesExterior({0.5, 0.5, 0.5}));
	geometry.synchronize();
	EXPECT_TRUE(collision.capture().certifiesExterior({0.5, 0.5, 0.5}));
	EXPECT_FALSE(old.certifiesExterior({0.5, 0.5, 0.5}));
}

TEST(ChunkGeometrySystemTest, CharacterCannotEnterUnpublishedNeighbor)
{
	spk::EngineHeadless engine;
	Collection collection;
	collection.attach(engine);
	Chunk empty;
	empty.setVolume(spk::Voxel::Volume::Builder({2, 2, 2}).build());
	collection.addChunk({0, 0, 0}, empty);
	auto &geometry = engine.addSystem<Chunk::GeometrySystem>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	geometry.bind(collection, definitions());
	geometry.synchronize();
	spk::CharacterMotor::Config config;
	config.gravity = 0;
	config.groundSnap = 0;
	const spk::Geometry::Capsule capsule{{{1.5, 0.5, 1}, {1.5, 1.25, 1}}, 0.2};
	const auto blocked = spk::CharacterMotor::step(collision.capture(), capsule, config, {{1, 0, 0}, false}, {}, 1);
	EXPECT_EQ(blocked.status, spk::CharacterMotor::Status::IncompleteCoverage);
	EXPECT_EQ(blocked.displacement, spk::Geometry::Vector{});
	collection.addChunk({1, 0, 0}, empty);
	geometry.synchronize();
	const auto allowed = spk::CharacterMotor::step(collision.capture(), capsule, config, {{1, 0, 0}, false}, {}, 1);
	ASSERT_EQ(allowed.status, spk::CharacterMotor::Status::Complete);
	EXPECT_EQ(allowed.displacement, (spk::Geometry::Vector{1, 0, 0}));
}
