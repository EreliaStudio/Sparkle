#pragma once

#include <filesystem>
#include <utility>

#include "simulation/voxel/mesher.hpp"

namespace sparkle_test::shape_cast
{
	inline auto opaqueVoxelRegistry()
	{
		spk::Voxel::Shape::Builder shapeBuilder;
		shapeBuilder.addFromJSON(spk::JSON::Value::loadFromFile(std::filesystem::path(SPARKLE_VOXEL_SHAPES_DIR) / "cube.json"));
		const auto shape = shapeBuilder.build();
		spk::Voxel::Definition::SlotMapping mapping;
		for (const auto &slot : shape.slots())
		{
			mapping.emplace(slot.name, spk::Voxel::Definition::Slot{"stone"});
		}
		spk::Voxel::Definition::Registry::Builder registryBuilder;
		registryBuilder.add(1, spk::Voxel::Definition(shape, std::move(mapping)));
		return registryBuilder.build();
	}

	// Two opaque voxel blocks separated by a two-cell opening.
	inline spk::Voxel::Geometry voxelOpening(bool filled = false)
	{
		const auto registry = opaqueVoxelRegistry();
		spk::Voxel::Volume::Builder volume({1, 4, 1});
		volume.bind(registry);
		volume.set({0, 0, 0}, 1);
		volume.set({0, 3, 0}, 1);
		if (filled)
		{
			volume.set({0, 1, 0}, 1);
			volume.set({0, 2, 0}, 1);
		}
		return spk::Voxel::Mesher{}.bake(volume.build(), registry);
	}
	inline spk::Voxel::Geometry voxelStairs()
	{
		const auto registry = opaqueVoxelRegistry();
		spk::Voxel::Volume::Builder volume({3, 3, 3});
		volume.bind(registry);
		for (unsigned x = 0; x < 3; ++x)
		{
			for (unsigned y = 0; y <= x; ++y)
			{
				for (unsigned z = 0; z < 3; ++z)
				{
					volume.set({x, y, z}, 1);
				}
			}
		}
		return spk::Voxel::Mesher{}.bake(volume.build(), registry);
	}
}
