#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "rendering/engine/skybox.hpp"

#include "voxel_world_fixture.hpp"

namespace sparkle_test::biome_showcase
{
	namespace terrain = voxel_world;
	inline constexpr spk::Vector2UInt ImageSize{1920, 1080};
	enum class Landscape
	{
		Canyon,
		Peaks,
		Plains,
		Sea,
		Cliffs,
		Terraces,
		Mixed,
		Dunes,
		Volcano,
		Coast
	};

	enum Material : std::uint32_t
	{
		Grass = 1,
		Soil,
		Rock,
		Sand,
		Terracotta,
		RedRock,
		Ochre,
		Chalk,
		Water,
		Concrete,
		Glass,
		Basalt,
		Snow,
		Bark,
		Needles,
		Leaves,
		Pebble,
		Deadwood,
		Coral,
		Marker
	};

	struct Tile
	{
		const char *name;
		std::array<std::uint8_t, 3> color;
		float opacity = 1.0f;
	};

	inline constexpr std::array<Tile, 20> Tiles{{{"grass", {104, 165, 71}}, {"soil", {126, 90, 61}}, {"rock", {132, 139, 143}}, {"sand", {222, 190, 130}}, {"terracotta", {191, 106, 66}}, {"red_rock", {145, 65, 49}}, {"ochre", {226, 158, 84}}, {"chalk", {231, 226, 206}}, {"water", {19, 89, 163}, 0.72f}, {"concrete", {147, 153, 164}}, {"glass", {83, 132, 160}}, {"basalt", {67, 64, 67}}, {"snow", {240, 244, 248}}, {"bark", {92, 60, 38}}, {"needles", {40, 96, 53}}, {"leaves", {75, 130, 48}}, {"pebble", {143, 121, 101}}, {"deadwood", {130, 91, 64}}, {"coral", {194, 116, 76}}, {"marker", {235, 188, 74}}}};

	inline terrain::Registry registry()
	{
		const auto cube = terrain::shape("cube");
		terrain::Registry::Builder builder;
		for (std::size_t i = 0; i < Tiles.size(); ++i)
		{
			spk::Voxel::Definition::SlotMapping slots;
			for (const auto &slot : cube.slots())
			{
				slots.emplace(slot.name, spk::Voxel::Definition::Slot{Tiles[i].name, Tiles[i].opacity});
			}
			builder.add(static_cast<std::uint32_t>(i + 1), spk::Voxel::Definition(cube, std::move(slots)));
		}
		return builder.build();
	}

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

	inline float smooth(float x)
	{
		x = std::clamp(x, 0.0f, 1.0f);
		return x * x * (3.0f - 2.0f * x);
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

	inline float shore(const spk::Vector2 &p)
	{
		return p.x - 5.0f * std::sin(p.y * 0.07f) - 2.0f * std::sin(p.y * 0.19f + 0.7f);
	}

	inline float canyonCenter(float z)
	{
		return 8.0f * std::sin(z * 0.07f);
	}


	using Prefab = spk::Voxel::Prefab;
	using Distribution = spk::World::Voxel::PrefabDistribution;

	inline Prefab tree(std::uint32_t height, bool conifer)
	{
		spk::Voxel::Volume::Builder volume({7, height, 7});
		for (std::uint32_t y = 0; y < height - 1; ++y)
		{
			volume.set({3, y, 3}, Bark);
		}
		for (std::uint32_t y = height / 3; y < height; ++y)
		{
			const int radius = conifer ? std::min(3, static_cast<int>((height - 1 - y) / 3)) : (y + 2 >= height ? 1 : 3);
			for (int z = -radius; z <= radius; ++z)
			{
				for (int x = -radius; x <= radius; ++x)
				{
					if (std::abs(x) + std::abs(z) <= radius + 1 && (x != 0 || z != 0 || y == height - 1))
					{
						volume.set({static_cast<unsigned>(x + 3), y, static_cast<unsigned>(z + 3)}, conifer ? Needles : Leaves);
					}
				}
			}
		}
		Prefab::Builder prefab(volume.build());
		prefab.setAnchor({3, 1, 3});
		return prefab.build();
	}

	inline Prefab deadTree()
	{
		spk::Voxel::Volume::Builder volume({5, 7, 5});
		for (std::uint32_t y = 0; y < 7; ++y)
		{
			volume.set({2, y, 2}, Deadwood);
		}
		volume.set({1, 3, 2}, Deadwood);
		volume.set({0, 4, 2}, Deadwood);
		volume.set({1, 4, 2}, Deadwood);
		volume.set({3, 5, 2}, Deadwood);
		volume.set({4, 6, 2}, Deadwood);
		volume.set({3, 6, 2}, Deadwood);
		Prefab::Builder prefab(volume.build());
		prefab.setAnchor({2, 1, 2});
		return prefab.build();
	}

	inline Prefab stone(std::uint32_t size, std::uint32_t material)
	{
		spk::Voxel::Volume::Builder volume({size, 3, size});
		const int center = static_cast<int>(size / 2);
		for (std::uint32_t y = 0; y < 3; ++y)
		{
			for (std::uint32_t z = 0; z < size; ++z)
			{
				for (std::uint32_t x = 0; x < size; ++x)
				{
					if (std::abs(static_cast<int>(x) - center) + std::abs(static_cast<int>(z) - center) + static_cast<int>(y) <= center + 1)
					{
						volume.set({x, y, z}, material);
					}
				}
			}
		}
		Prefab::Builder prefab(volume.build());
		prefab.setAnchor({center, 1, center});
		return prefab.build();
	}

	inline Prefab seaMarker()
	{
		spk::Voxel::Volume::Builder volume({3, 9, 3});
		for (std::uint32_t y = 0; y < 9; ++y)
		{
			volume.set({1, y, 1}, y < 6 ? Deadwood : Marker);
		}
		for (std::uint32_t x = 0; x < 3; ++x)
		{
			volume.set({x, 7, 1}, Marker);
			volume.set({1, 7, x}, Marker);
		}
		Prefab::Builder prefab(volume.build());
		prefab.setAnchor({1, 0, 1});
		return prefab.build();
	}

	class LandscapeBiome final : public spk::World::Voxel::Biome
	{
	private:
		Landscape _type;
		spk::Perlin _broad{1103};
		spk::Perlin _detail{2909};

		struct VolcanicBasin
		{
			spk::Vector2 center;
			spk::Vector2 radius;
			float depth;
		};

		// World-space relief: overlapping volcanic ridges and asymmetric foothills.
		float _volcanicMassif(const spk::Vector2 &p) const
		{
			const float broad = static_cast<float>(_broad.sample2D(p.x, p.y, -1.0f, 1.0f));
			const float detail = static_cast<float>(_detail.sample2D(p.x, p.y, -1.0f, 1.0f));
			const float u = p.x + 6.0f * broad;
			const float v = p.y + 4.0f * detail;
			const auto ridge = [u, v](float x, float z, float radiusX, float radiusZ, float angle, float height) {
				const float dx = u - x;
				const float dz = v - z;
				const float along = (dx * std::cos(angle) + dz * std::sin(angle)) / radiusX;
				const float across = (-dx * std::sin(angle) + dz * std::cos(angle)) / radiusZ;
				return height * (1.0f - smooth(std::sqrt(along * along + across * across)));
			};
			const float main = ridge(-14, -8, 43, 30, 0.38f, 39);
			const float east = ridge(21, 14, 34, 25, -0.62f, 26);
			const float north = ridge(-26, 24, 27, 20, 0.9f, 18);
			const float spur = ridge(12, -31, 33, 16, -0.8f, 13);
			return 5.0f + main + east + north + spur + 3.0f * broad + 1.6f * detail;
		}

		float _volcanicHeight(const spk::Vector2 &p, float broad, float detail) const
		{
			// Shallow, closed basins at different elevations; no liquid voxels.
			static constexpr std::array<VolcanicBasin, 3> basins{{{{-14, -8}, {9, 7}, 5.0f}, {{21, 14}, {7, 5}, 3.5f}, {{-26, 24}, {6, 5}, 3.0f}}};
			float height = _volcanicMassif(p);
			for (const auto &basin : basins)
			{
				const float dx = (p.x - basin.center.x) / basin.radius.x;
				const float dz = (p.y - basin.center.y) / basin.radius.y;
				const float distance = std::sqrt(dx * dx + dz * dz) * (1.0f + 0.08f * broad + 0.06f * detail);
				if (distance >= 1.35f)
				{
					continue;
				}
				const float rim = _volcanicMassif(basin.center) + 0.8f;
				const float bowl = rim - basin.depth * (1.0f - smooth((distance - 0.28f) / 0.6f));
				const float blend = 1.0f - smooth((distance - 0.9f) / 0.45f);
				height += (bowl - height) * blend;
			}
			return std::clamp(height, 2.0f, 59.0f);
		}

		void _layer(std::uint32_t id, std::uint32_t thickness)
		{
			Stratum stratum;
			stratum.materials = {{id, 1}};
			stratum.thickness = Stratum::Thickness::Fixed{thickness};
			strata().push_back(std::move(stratum));
		}

		void _base(std::uint32_t id)
		{
			Stratum stratum;
			stratum.materials = {{id, 1}};
			stratum.thickness = Stratum::Thickness::Infinite{};
			strata().push_back(std::move(stratum));
		}


		void _configureScenery(Landscape type)
		{
			const auto add = [&](std::uint64_t index, std::vector<Distribution::Choice> choices, spk::Vector2UInt spacing, spk::Vector2UInt jitter, double probability) {
				prefabRules().push_back({
					.id = 100 * (static_cast<std::uint64_t>(type) + 1) + index,
					.choices = std::move(choices),
					.spacing = spacing,
					.jitter = jitter,
					.probability = probability});
			};
			switch (type)
			{
			case Landscape::Peaks:
				add(1, {{tree(16, true), 2}, {tree(21, true), 1}}, {9, 9}, {3, 3}, 0.82);
				add(2, {{stone(5, Pebble), 1}}, {14, 14}, {4, 4}, 0.55);
				break;
			case Landscape::Canyon:
				add(1, {{stone(3, Pebble), 3}, {stone(5, Pebble), 1}}, {5, 5}, {2, 2}, 0.85);
				add(2, {{deadTree(), 1}}, {13, 13}, {4, 4}, 0.60);
				break;
			case Landscape::Plains:
				add(1, {{tree(9, false), 2}, {tree(12, false), 1}}, {15, 15}, {5, 5}, 0.65);
				add(2, {{stone(3, Pebble), 1}}, {11, 11}, {3, 3}, 0.45);
				break;
			case Landscape::Sea:
				add(1, {{stone(3, Coral), 2}, {stone(5, Coral), 1}}, {7, 7}, {2, 2}, 0.65);
				add(2, {{seaMarker(), 1}}, {30, 30}, {5, 5}, 0.70);
				break;
			case Landscape::Cliffs:
				add(1, {{tree(9, true), 1}}, {13, 13}, {3, 3}, 0.65);
				add(2, {{stone(5, Pebble), 1}}, {8, 8}, {2, 2}, 0.70);
				break;
			case Landscape::Terraces:
				add(1, {{tree(10, false), 1}}, {11, 11}, {3, 3}, 0.65);
				add(2, {{stone(3, Pebble), 1}}, {9, 9}, {3, 3}, 0.55);
				break;
			case Landscape::Dunes:
				add(1, {{stone(3, Pebble), 3}, {stone(5, Pebble), 1}}, {9, 9}, {3, 3}, 0.65);
				add(2, {{deadTree(), 1}}, {24, 24}, {5, 5}, 0.30);
				break;
			case Landscape::Volcano:
				add(1, {{stone(5, Pebble), 1}, {stone(3, Deadwood), 1}}, {7, 7}, {2, 2}, 0.75);
				break;
			default:
				break;
			}
		}

	public:
		explicit LandscapeBiome(Landscape type) :
			_type(type)
		{
			_broad.setFrequency(0.045f);
			_broad.setOctaves(1);
			_detail.setFrequency(0.15f);
			_detail.setOctaves(1);
			switch (type)
			{
			case Landscape::Canyon:
				_base(Rock);
				break;
			case Landscape::Peaks:
				_layer(Grass, 1);
				_layer(Soil, 2);
				_base(Rock);
				break;
			case Landscape::Plains:
				_layer(Grass, 1);
				_layer(Soil, 4);
				_base(Rock);
				break;
			case Landscape::Sea:
				_layer(Sand, 3);
				_base(Rock);
				break;
			case Landscape::Cliffs:
				_layer(Grass, 1);
				_base(Chalk);
				break;
			case Landscape::Terraces:
				_layer(Grass, 1);
				_layer(Soil, 2);
				_base(Rock);
				break;
			case Landscape::Dunes:
				_base(Sand);
				break;
			default:
				_layer(Basalt, 3);
				_base(Rock);
				break;
			}
			_configureScenery(type);
		}

		float groundHeight(const spk::Vector2 &p) const override
		{
			const float broad = static_cast<float>(_broad.sample2D(p.x, p.y, -1.0f, 1.0f));
			const float detail = static_cast<float>(_detail.sample2D(p.x, p.y, -1.0f, 1.0f));
			switch (_type)
			{
			case Landscape::Canyon:
				return 4.0f + 37.0f * smooth((std::abs(p.x - canyonCenter(p.y)) - 5.0f) / 13.0f) + 2.0f * broad;
			case Landscape::Peaks:
			{
				// Overlapping, jittered mountain masses with broad foothills and irregular ridges.
				const float u = p.x + 7.0f * broad;
				const float v = p.y + 7.0f * detail;
				constexpr float spacing = 40.0f;
				const auto cx = static_cast<std::int32_t>(std::floor(u / spacing));
				const auto cz = static_cast<std::int32_t>(std::floor(v / spacing));
				float massif = 0.0f;
				for (int z = -1; z <= 1; ++z)
				{
					for (int x = -1; x <= 1; ++x)
					{
						const auto hash = terrain::hash(cx + x, cz + z, 3109);
						const float centerX = (cx + x + 0.5f) * spacing + static_cast<float>(hash % 17) - 8.0f;
						const float centerZ = (cz + z + 0.5f) * spacing + static_cast<float>((hash >> 5) % 17) - 8.0f;
						const float dx = u - centerX;
						const float dz = v - centerZ;
						const float angle = static_cast<float>((hash >> 10) % 16) * 0.19634954f;
						const float along = dx * std::cos(angle) + dz * std::sin(angle);
						const float across = -dx * std::sin(angle) + dz * std::cos(angle);
						const float radiusX = 29.0f + static_cast<float>((hash >> 14) % 9);
						const float radiusZ = 23.0f + static_cast<float>((hash >> 18) % 10);
						const float distance = std::sqrt((along / radiusX) * (along / radiusX) + (across / radiusZ) * (across / radiusZ));
						const float height = 31.0f + static_cast<float>((hash >> 23) % 15);
						const float slope = 1.0f - smooth(distance);
						massif = std::max(massif, height * slope);
					}
				}
				const float ridge = 1.0f - std::abs(detail);
				return std::clamp(7.0f + 4.0f * broad + massif * (0.85f + 0.15f * ridge) + 2.5f * detail, 2.0f, 59.0f);
			}
			case Landscape::Plains:
				return 8.0f + 5.0f * broad + 0.8f * detail;
			case Landscape::Sea:
				return -5.0f + 4.0f * smooth((shore(p) + 16.0f) / 16.0f) + broad;
			case Landscape::Cliffs:
			{
				const float inland = shore(p) + 2.0f * broad;
				const float ledge = 9.0f + 3.0f * std::sin(p.y * 0.12f);
				const float foot = smooth((inland - 2.0f) / 5.0f);
				const float face = smooth((inland - ledge) / (4.0f + 2.0f * broad));
				return 2.0f + 8.0f * foot + 23.0f * face + 2.0f * broad + 0.8f * detail;
			}
			case Landscape::Terraces:
				return 5.0f + 4.0f * std::floor(std::clamp(1.7f + 1.8f * broad + 0.6f * detail, 0.0f, 3.9f));
			case Landscape::Dunes:
				return 9.0f + 6.0f * std::sin(p.x * 0.22f + 1.4f * std::sin(p.y * 0.06f)) + 2.0f * broad;
			case Landscape::Volcano:
				return _volcanicHeight(p, broad, detail);
			case Landscape::Coast:
			case Landscape::Mixed:
				break;
			}
			return 0.0f; // Composite landscapes are resolved by their distribution passes.
		}
	};

	class Generator final : public spk::World::Voxel::Biome::Generator<terrain::Chunk, 2>
	{
	private:
		using Base = spk::World::Voxel::Biome::Generator<terrain::Chunk, 2>;
		using BiomePointer = const spk::World::SurfaceBiome *;

		class FixedDistribution final : public Base::DistributionPass<BiomePointer>
		{
		protected:
			BiomePointer _prepareDistribution(const spk::World::Biome::Registry &registry) const override
			{
				return dynamic_cast<BiomePointer>(registry.get("landscape"));
			}

			void _distribute(const spk::Vector2 &, const BiomePointer &biome, Cell &cell) const override
			{
				cell[0] = {biome, 1.0f};
			}
		};

		using CoastData = std::array<BiomePointer, 2>;
		class CoastDistribution final : public Base::DistributionPass<CoastData>
		{
		protected:
			CoastData _prepareDistribution(const spk::World::Biome::Registry &registry) const override
			{
				return {dynamic_cast<BiomePointer>(registry.get("sea")), dynamic_cast<BiomePointer>(registry.get("cliffs"))};
			}

			void _distribute(const spk::Vector2 &p, const CoastData &biomes, Cell &cell) const override
			{
				const float land = smooth((shore(p) + 1.0f) / 3.0f);
				cell[0] = {biomes[0], 1.0f - land};
				cell[1] = {biomes[1], land};
			}
		};

		class MixedDistribution final : public Base::DistributionPass<CoastData>
		{
		private:
			spk::Perlin _placement{7219};

		public:
			MixedDistribution()
			{
				_placement.setFrequency(0.018f);
				_placement.setOctaves(2);
			}

		protected:
			CoastData _prepareDistribution(const spk::World::Biome::Registry &registry) const override
			{
				return {dynamic_cast<BiomePointer>(registry.get("plains")), dynamic_cast<BiomePointer>(registry.get("peaks"))};
			}

			void _distribute(const spk::Vector2 &p, const CoastData &biomes, Cell &cell) const override
			{
				const float noise = static_cast<float>(_placement.sample2D(p.x, p.y, -1.0f, 1.0f));
				const float mountains = smooth((p.x + 20.0f * noise + 12.0f) / 24.0f);
				cell[0] = {biomes[0], 1.0f - mountains};
				cell[1] = {biomes[1], mountains};
			}
		};

		// Optional application pass: the standard strata pass still resolves all
		// solid terrain. This pass adds sea water or exposes absolute rock bands.
		class DetailPass final : public Base::Pass
		{
		private:
			Landscape _type;

		public:
			explicit DetailPass(Landscape type) :
				_type(type)
			{
			}

			std::uint64_t mask() const override
			{
				return 256;
			}
			std::uint64_t dependencyMask() const override
			{
				return 8;
			}
			void apply(const terrain::Coordinate &coordinate, Context &context) override
			{
				auto &data = context.data();
				auto &builder = data.chunk(coordinate).builder;
				const auto &column = std::as_const(data).column(coordinate);
				const auto origin = terrain::Chunk::chunkCoordinateToWorld(coordinate);
				for (auto &&[position, instance] : *column.strata)
				{
					for (std::uint32_t y = 0; y < 16; ++y)
					{
						const auto altitude = origin.y + static_cast<std::int32_t>(y);
						const auto id = instance->voxelIDAt(static_cast<double>(altitude));
						if ((_type == Landscape::Sea || _type == Landscape::Coast) && id == 0 && altitude <= 0)
						{
							builder.set({position.x, y, position.y}, Water);
						}
						else if (_type == Landscape::Canyon && id == Rock)
						{
							// The canyon profile reaches its plateau at distance 18. Leave a
							// two-voxel setback so the cap never follows the descending wall.
							const float worldX = static_cast<float>(origin.x + position.x);
							const float worldZ = static_cast<float>(origin.z + position.y);
							const auto surface = instance->firstEmptyAbove();
							const bool cap = std::abs(worldX - canyonCenter(worldZ)) >= 20.0f &&
											 surface && altitude == *surface - 1;
							const int band = static_cast<int>((altitude % 12 + 12) % 12);
							builder.set({position.x, y, position.y}, cap ? Terracotta : (band < 4 ? RedRock : (band < 8 ? Terracotta : Ochre)));
						}
					}
				}
			}
		};

		spk::World::Biome::Registry _biomes;

	public:
		Generator(const terrain::Registry &definitions, Landscape type)
		{
			if (type == Landscape::Coast)
			{
				_biomes.add<LandscapeBiome>("sea", Landscape::Sea);
				_biomes.add<LandscapeBiome>("cliffs", Landscape::Cliffs);
			}
			else if (type == Landscape::Mixed)
			{
				_biomes.add<LandscapeBiome>("plains", Landscape::Plains);
				_biomes.add<LandscapeBiome>("peaks", Landscape::Peaks);
			}
			else
			{
				_biomes.add<LandscapeBiome>("landscape", type);
			}
			bind(&_biomes);
			bind(&definitions);
			if (type == Landscape::Coast)
			{
				addPass<CoastDistribution>();
			}
			else if (type == Landscape::Mixed)
			{
				addPass<MixedDistribution>();
			}
			else
			{
				addPass<FixedDistribution>();
			}
			addPass<CombinationPass>(HeightCombination::Weighted);
			addPass<StrataGeneration>();
			addPass<Application>();
			if (type == Landscape::Canyon || type == Landscape::Sea || type == Landscape::Coast)
			{
				addPass<DetailPass>(type);
			}
			configurePrefabs(terrain::Seed);
			addPass<PrefabDistributionPass>();
			addPass<PrefabNeighborhoodPass>();
			addPass<PrefabApplicationPass>();
		}
	};
}
