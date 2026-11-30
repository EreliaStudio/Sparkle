#include <gtest/gtest.h>

#include <filesystem>
#include <utility>

#include "container/json/object.hpp"
#include "engine/engine_headless.hpp"
#include "world/voxel/walking_graph_builder.hpp"

TEST(VoxelWalkingGraphTest, FlatChunkRoutesAndEditInvalidation)
{
	using Chunk = spk::World::Voxel::Chunk<4, 4, 4>;
	using Collection = spk::World::ChunkCollection<Chunk>;
	using Builder = spk::World::Voxel::WalkingGraphBuilder<4, 4, 4>;
	spk::Voxel::Shape::Builder shapeBuilder;
	shapeBuilder.addFromJSON(spk::JSON::Value::loadFromFile(std::filesystem::path(SPARKLE_VOXEL_SHAPES_DIR) / "cube.json"));
	const auto shape = shapeBuilder.build();
	spk::Voxel::Definition::SlotMapping slots;
	for (const auto &slot : shape.slots())
	{
		slots.emplace(slot.name, spk::Voxel::Definition::Slot{slot.name});
	}
	spk::Voxel::Definition::Registry::Builder definitions;
	definitions.add(1, spk::Voxel::Definition(shape, std::move(slots)));
	spk::Voxel::Volume::Builder volume({4, 4, 4});
	for (std::uint32_t x = 0; x < 4; ++x)
	{
		for (std::uint32_t z = 0; z < 4; ++z)
		{
			volume.set({x, 0, z}, 1);
		}
	}
	Chunk chunk;
	chunk.setVolume(volume.build());
	spk::EngineHeadless engine;
	Collection collection;
	collection.attach(engine);
	collection.addChunk({0, 0, 0}, chunk);
	auto &geometry = engine.addSystem<Chunk::GeometrySystem>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	geometry.bind(collection, definitions.build());
	geometry.synchronize();
	const auto product = Builder::build(geometry, collision.capture(), {{0, 0, 0}}, {});
	EXPECT_TRUE(product.isCurrent(geometry));
	const auto a = product.graph.nearest({0.5, 1, 0.5}, 0.01);
	const auto b = product.graph.nearest({3.5, 1, 3.5}, 0.01);
	ASSERT_TRUE(a);
	ASSERT_TRUE(b);
	EXPECT_EQ(product.graph.route(*a, *b).status, Builder::Graph::Status::Complete);
	collection.at({0, 0, 0}).setVolume(spk::Voxel::Volume::Builder({4, 4, 4}).build());
	EXPECT_FALSE(product.isCurrent(geometry));
	const auto pending = Builder::build(geometry, collision.capture(), {{0, 0, 0}}, {});
	EXPECT_FALSE(pending.graph.coverageComplete());
}
