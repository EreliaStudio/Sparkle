#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/rendering/3d/skybox.hpp"
#include "engine/rendering/voxel/palette.hpp"

#include "../../../../tests/common/voxel/biome_showcase_generation.hpp"

namespace sparkle_test::biome_showcase
{
	inline constexpr spk::Vector2UInt ImageSize{1920, 1080};

	class Atlas final : public spk::Texture
	{
	public:
		Atlas()
		{
			constexpr std::uint32_t TileSize = 16;
			constexpr std::uint32_t Width = TileSize * Tiles.size();
			std::array<std::uint8_t, Width * TileSize * 4> pixels{};
			for (std::uint32_t tile = 0; tile < Tiles.size(); ++tile)
			{
				for (std::uint32_t y = 0; y < TileSize; ++y)
				{
					for (std::uint32_t x = 0; x < TileSize; ++x)
					{
						const bool edge = x == 0 || y == 0 || x == TileSize - 1 || y == TileSize - 1;
						const int variation = static_cast<int>(terrain::hash(static_cast<std::int32_t>(tile * TileSize + x), static_cast<std::int32_t>(y), terrain::Seed) % 13) - 6;
						const auto index = (y * Width + tile * TileSize + x) * 4;
						for (std::size_t channel = 0; channel < 3; ++channel)
						{
							const int color = Tiles[tile].color[channel] + variation;
							pixels[index + channel] = static_cast<std::uint8_t>(std::clamp(edge ? color * 9 / 10 : color, 0, 255));
						}
						pixels[index + 3] = 255;
					}
				}
			}
			setPixels(std::span<const std::uint8_t>(pixels), {Width, TileSize}, Format::RGBA);
			validate();
		}
	};

	inline spk::Palette palette(const Atlas &atlas)
	{
		spk::Voxel::Palette::Builder result;
		for (std::uint32_t tile = 0; tile < Tiles.size(); ++tile)
		{
			spk::Material::Builder material;
			material.add("albedo", atlas, spk::Texture::Section::fromPixels(atlas.size(), {tile * 16, 0}, {16, 16}));
			result.setMaterial(Tiles[tile].name, material.build());
		}
		return result.build();
	}

	// One shared atlas for the six standard Skybox materials. Sampling the
	// normalized direction keeps the horizon and cloud pattern coherent at seams.
	class DaylightSky final : public spk::Texture
	{
	public:
		static constexpr std::uint32_t FaceSize = 256;

		DaylightSky()
		{
			constexpr std::uint32_t Width = FaceSize * spk::Skybox::FaceCount;
			std::vector<std::uint8_t> pixels(Width * FaceSize * 4);
			for (std::uint32_t face = 0; face < spk::Skybox::FaceCount; ++face)
			{
				for (std::uint32_t y = 0; y < FaceSize; ++y)
				{
					for (std::uint32_t x = 0; x < FaceSize; ++x)
					{
						const float u = 2.0f * (static_cast<float>(x) + 0.5f) / FaceSize - 1.0f;
						const float v = 1.0f - 2.0f * (static_cast<float>(y) + 0.5f) / FaceSize;
						const std::array<spk::Vector3, 6> directions{{{1, v, -u}, {-1, v, u}, {u, 1, v}, {u, -1, -v}, {-u, v, 1}, {u, v, -1}}};
						const auto &direction = directions[face];
						const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
						const float altitude = direction.y / length;
						const float elevation = std::sqrt(std::max(0.0f, altitude));
						const float below = smooth(std::max(0.0f, -altitude));
						const float cloudField = std::sin(13.0f * direction.x / length + 3.0f * std::sin(11.0f * direction.z / length)) + 0.55f * std::sin(21.0f * direction.z / length - 6.0f * altitude);
						const float cloud = 0.55f * smooth((cloudField - 0.7f) / 0.65f) * smooth(altitude * 5.0f) * (1.0f - smooth((altitude - 0.65f) / 0.35f));
						const std::array<float, 3> horizon{185.0f, 217.0f, 246.0f};
						const std::array<float, 3> zenith{34.0f, 105.0f, 210.0f};
						const std::array<float, 3> nadir{150.0f, 174.0f, 191.0f};
						const auto index = (y * Width + face * FaceSize + x) * 4;
						for (std::size_t channel = 0; channel < horizon.size(); ++channel)
						{
							const float sky = horizon[channel] + (zenith[channel] - horizon[channel]) * elevation + (nadir[channel] - horizon[channel]) * below;
							pixels[index + channel] = static_cast<std::uint8_t>(sky + (250.0f - sky) * cloud);
						}
						pixels[index + 3] = 255;
					}
				}
			}
			setPixels(std::span<const std::uint8_t>(pixels), {Width, FaceSize}, Format::RGBA);
			validate();
		}

		void bind(spk::Skybox &skybox) const
		{
			for (std::uint32_t face = 0; face < spk::Skybox::FaceCount; ++face)
			{
				spk::Material::Builder material;
				material.add("albedo", *this, spk::Texture::Section::fromPixels(size(), {face * FaceSize, 0}, {FaceSize, FaceSize}));
				skybox.setMaterial(static_cast<spk::Skybox::Face>(face), material.build());
			}
		}
	};

}
