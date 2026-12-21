#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "container/json/object.hpp"
#include "math/perlin.hpp"
#include "simulation/voxel/definition.hpp"
#include "simulation/world/voxel/biome_generator.hpp"
#include "simulation/world/voxel/chunk.hpp"

namespace sparkle_test::voxel_world
{
	using Chunk = spk::World::Voxel::Chunk<16, 16, 16>;
	using Coordinate = spk::World::ChunkCoordinate;
	using Builder = spk::Voxel::Volume::Builder;
	using Registry = spk::Voxel::Definition::Registry;

	constexpr std::uint32_t Seed = 0xC0FFEE42u;

	// No global PRNG: every sample depends only on the seed and absolute world
	// coordinates, including negative ones. Generation order cannot alter a chunk.
	[[nodiscard]] inline std::uint32_t hash(std::int32_t x, std::int32_t z, std::uint32_t seed) noexcept
	{
		std::uint32_t value = seed ^ (static_cast<std::uint32_t>(x) * 0x9E3779B9u) ^
							  (static_cast<std::uint32_t>(z) * 0x85EBCA6Bu);
		value ^= value >> 16;
		value *= 0x7FEB352Du;
		value ^= value >> 15;
		value *= 0x846CA68Bu;
		return value ^ (value >> 16);
	}

	[[nodiscard]] inline spk::Voxel::Shape shape(const char *name)
	{
		spk::Voxel::Shape::Builder builder;
		builder.addFromJSON(
			spk::JSON::Value::loadFromFile(std::filesystem::path(SPARKLE_VOXEL_SHAPES_DIR) / (std::string(name) + ".json")));
		return builder.build();
	}

}
