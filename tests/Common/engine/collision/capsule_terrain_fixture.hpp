#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>

#include "engine/collision/chunk_collider.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/world/chunk_collection.hpp"
#include "engine/world/voxel/chunk_mesher.hpp"

namespace sparkle_test::capsule_terrain
{
	using Chunk = spk::World::Voxel::Chunk<8, 4, 8>;
	using Registry = spk::Voxel::Definition::Registry;
	using Coordinate = spk::World::ChunkCoordinate;

	enum class Layout
	{
		Flat,
		Wall,
		Corridor,
		Slope,
		Stair,
		Opening,
		OpeningWithBackWall,
		Ceiling
	};

	// All coordinates are in chunk space, with the floor surface at y=1.
	// Physics and golden tests run the same 41 fixed 50 ms updates.
	struct MotionCase
	{
		const char *name;
		Layout layout;
		spk::Vector3 start;
		spk::Vector3 velocity;
		spk::Vector3 expectedPosition;
		spk::Vector3 expectedVelocity;
		float radius = 0.35f;
		float halfSegmentLength = 0.6f;
		bool adjacentChunk = false;
	};

	inline const MotionCase motionCases[] = {
		{"ReverseWall", Layout::Wall, {7.8f, 2.1f, 3.5f}, {-2, 0, 0}, {7.35f, 2.1f, 3.5f}, {}},
		{"FloorGlide", Layout::Flat, {1.5f, 1.95f, 2.5f}, {2, 0, 1}, {5.6f, 1.95f, 4.55f}, {2, 0, 1}},
		{"FallAndSlide", Layout::Flat, {1.5f, 3.5f, 2.5f}, {2, -2, 1}, {5.6f, 1.95f, 4.55f}, {2, 0, 1}},
		{"SimultaneousFloorAndWall", Layout::Wall, {3.65f, 3.95f, 3.5f}, {2, -2, 0.5f}, {5.65f, 1.95f, 4.525f}, {0, 0, 0.5f}},
		{"SimultaneousCorner", Layout::Corridor, {3.65f, 2.1f, 4.65f}, {2, 0, 2}, {5.65f, 2.1f, 6.65f}, {}},
		{"WallGlide", Layout::Wall, {5.65f, 2.1f, 1.75f}, {0, 0, 2}, {5.65f, 2.1f, 5.85f}, {0, 0, 2}},
		{"WallGlideIntoCorner", Layout::Corridor, {5.65f, 2.1f, 3.5f}, {0, 0, 2}, {5.65f, 2.1f, 6.65f}, {}},
		{"LeaveWall", Layout::Wall, {5.65f, 2.1f, 3.5f}, {-2, 0, 0}, {1.55f, 2.1f, 3.5f}, {-2, 0, 0}},
		{"TraverseOpening", Layout::Opening, {1.5f, 2.1f, 3.5f}, {2.5f, 0, 0}, {6.625f, 2.1f, 3.5f}, {2.5f, 0, 0}},
		{"OpeningThenBackWall", Layout::OpeningWithBackWall, {1.5f, 2.1f, 3.5f}, {2.5f, 0, 0}, {5.65f, 2.1f, 3.5f}, {}},
		{"OpeningFrameStopsCapsule", Layout::Opening, {1.5f, 2.1f, 2.5f}, {2.5f, 0, 0}, {3.65f, 2.1f, 2.5f}, {}},
		{"CeilingContact", Layout::Ceiling, {4.5f, 1.6f, 3.5f}, {0, 2, 0}, {4.5f, 2.5f, 3.5f}, {}, 0.25f, 0.25f},
		{"GlideAcrossChunkSeam", Layout::Flat, {6.5f, 1.95f, 3.5f}, {2, 0, 0}, {10.6f, 1.95f, 3.5f}, {2, 0, 0}, 0.35f, 0.6f, true},
		{"FastWallImpact", Layout::Wall, {0.5f, 2.1f, 3.5f}, {20, 0, 0}, {5.65f, 2.1f, 3.5f}, {}}};

	inline Registry definitions()
	{
		Registry::Builder registry;
		std::uint32_t id = 1;
		for (const char *name : {"cube", "slope", "stair"})
		{
			spk::Voxel::Shape::Builder builder;
			builder.addFromJSON(spk::JSON::Value::loadFromFile(std::filesystem::path(SPARKLE_VOXEL_SHAPES_DIR) / (std::string(name) + ".json")));
			const auto shape = builder.build();
			spk::Voxel::Definition::SlotMapping mapping;
			for (const auto &slot : shape.slots())
			{
				mapping.emplace(slot.name, spk::Voxel::Definition::Slot{"stone", 1.0f});
			}
			registry.add(id++, spk::Voxel::Definition(shape, std::move(mapping)));
		}
		return registry.build();
	}

	inline Chunk generate(const Registry &registry, Layout layout)
	{
		spk::Voxel::Volume::Builder volume({8, 4, 8});
		volume.bind(registry);
		for (std::uint32_t x = 0; x < 8; ++x)
		{
			for (std::uint32_t z = 0; z < 8; ++z)
			{
				volume.set({x, 0, z}, 1);
				if ((layout == Layout::Wall || layout == Layout::Corridor) && x == 6)
				{
					volume.set({x, 1, z}, 1);
					volume.set({x, 2, z}, 1);
				}
				if (layout == Layout::Corridor && (z == 0 || z == 7))
				{
					volume.set({x, 1, z}, 1);
					volume.set({x, 2, z}, 1);
				}
				if (((layout == Layout::Opening || layout == Layout::OpeningWithBackWall) && x == 4 && (z < 3 || z > 4)) || (layout == Layout::OpeningWithBackWall && x == 6))
				{
					volume.set({x, 1, z}, 1);
					volume.set({x, 2, z}, 1);
				}
				if (layout == Layout::Ceiling && x >= 3 && x <= 5 && z >= 2 && z <= 5)
				{
					volume.set({x, 3, z}, 1);
				}
				if ((layout == Layout::Slope || layout == Layout::Stair) && z >= 2 && z <= 5)
				{
					if (x == 4)
					{
						volume.set({x, 1, z}, layout == Layout::Slope ? 2 : 3);
					}
					if (x >= 5)
					{
						volume.set({x, 1, z}, 1);
					}
				}
			}
		}
		Chunk chunk;
		chunk.setVolume(volume.build());
		return chunk;
	}

	struct Terrain
	{
		Registry registry = definitions();
		spk::World::ChunkCollection<Chunk> chunks;

		void add(Coordinate coordinate, Layout layout)
		{
			chunks.addChunk(coordinate, generate(registry, layout));
		}

		[[nodiscard]] spk::Voxel::Geometry bake(Coordinate coordinate) const
		{
			Chunk::Mesher mesher(chunks, coordinate);
			return mesher.bake(chunks.at(coordinate).volume(), registry);
		}

		template <typename TCollider = spk::MeshCollider>
		void attach(spk::EngineHeadless &engine, spk::Collider::GroupMask groups = {})
		{
			for (auto &[coordinate, entry] : chunks)
			{
				auto &collider = entry.entity().addComponent<TCollider>();
				collider.bind(bake(coordinate).depthMesh());
				collider.setGroupMask(groups);
			}
			chunks.attach(engine);
		}
	};
}
