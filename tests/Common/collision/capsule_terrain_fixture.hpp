#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>

#include "collision/chunk_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "world/chunk_collection.hpp"
#include "world/voxel/chunk_mesher.hpp"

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
		Stair
	};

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
		void attach(spk::EngineHeadless &engine)
		{
			for (auto &[coordinate, entry] : chunks)
			{
				entry.entity().addComponent<TCollider>().bind(bake(coordinate).depthMesh());
			}
			chunks.attach(engine);
		}
	};
}
