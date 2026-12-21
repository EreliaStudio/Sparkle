#pragma once
#include "simulation/world/voxel/prefab_distribution.hpp"
#include "voxel_world_fixture.hpp"
#include <map>

namespace sparkle_test::prefab_showcase
{
	using Asset = spk::Voxel::Prefab;
	using H = spk::Voxel::Shape::HorizontalOrientation;
	using Distribution = spk::World::Voxel::PrefabDistribution;
	enum class SceneType
	{
		Forest,
		Transition,
		Hall,
		Viaduct,
		Negative,
		Vertical,
		Buried,
		Rotations,
		Priority,
		Landscape,
		Outside,
		Shadows
	};

	inline auto definitions()
	{
		auto base = voxel_world::registry();
		voxel_world::Registry::Builder b;
		for (unsigned i = 1; i <= 7; ++i)
		{
			b.add(i, base[i]);
		}
		const auto cube = voxel_world::shape("cube");
		b.add(8, voxel_world::definition(cube, "dirt"));
		b.add(9, voxel_world::definition(cube, "grass"));
		b.add(10, voxel_world::definition(cube, "stone"));
		b.add(11, voxel_world::definition(cube, "sand"));
		return b.build();
	}

	template <typename Paint>
	Asset build(spk::Vector3UInt size, spk::Vector3Int anchor, Paint paint)
	{
		spk::Voxel::Volume::Builder geometry(size);
		for (unsigned z = 0; z < size.z; ++z)
		{
			for (unsigned y = 0; y < size.y; ++y)
			{
				for (unsigned x = 0; x < size.x; ++x)
				{
					const auto id = paint(int(x), int(y), int(z));
					if (id)
					{
						geometry.set({x, y, z}, id);
					}
				}
			}
		}
		Asset::Builder asset(geometry.build());
		asset.setAnchor(anchor);
		return asset.build();
	}

	inline auto assets()
	{
		std::map<std::string, Asset> b;
		b.emplace("fir", build({9, 13, 9}, {4, 0, 4}, [](int x, int y, int z) {
					  const int r = std::max(std::abs(x - 4), std::abs(z - 4));
					  if (y < 10 && x == 4 && z == 4)
					  {
						  return 8;
					  }
					  if (y < 3)
					  {
						  return 0;
					  }
					  const int radius = y <= 6 ? 4 - (y - 3) : y <= 9 ? 3 - (y - 7)
																	   : 2 - (y - 10);
					  return r <= radius && std::abs(x - 4) + std::abs(z - 4) <= radius + 1 ? 9 : 0;
				  }));
		b.emplace("cairn", build({7, 8, 6}, {3, 0, 2}, [](int x, int y, int z) {
					  const int dx = x - (y < 3 ? 3 : 4), dz = z - 2;
					  const int radius = y < 3 ? 3 : y < 6 ? 2
														   : 1;
					  return dx * dx + dz * dz <= radius * radius + 1 ? (y == 7 ? 11 : 10) : 0;
				  }));
		b.emplace("hall", build({23, 14, 13}, {11, 0, 6}, [](int x, int y, int z) {
					  const auto edge = x == 1 || x == 21 || z == 1 || z == 11;
					  if (y == 0)
					  {
						  return 10;
					  }
					  if (y <= 7 && edge)
					  {
						  if ((x == 1 || x == 21) && std::abs(z - 6) <= 1 && y < 5)
						  {
							  return 0;
						  }
						  if (y >= 3 && y <= 5 && x % 5 >= 2 && x % 5 <= 3 && (z == 1 || z == 11))
						  {
							  return 0;
						  }
						  return y == 1 ? 10 : (x % 5 == 1 || y == 7 ? 8 : 11);
					  }
					  if (y == 13 - std::abs(z - 6))
					  {
						  return 8;
					  }
					  return (x == 1 || x == 21) && y >= 8 && y < 13 - std::abs(z - 6) ? 11 : 0;
				  }));
		b.emplace("viaduct", build({37, 10, 5}, {1, 0, 2}, [](int x, int y, int z) {
					  const int dx = x % 12 - 6;
					  if (y == 8)
					  {
						  return 11;
					  }
					  if (y == 9)
					  {
						  return (z == 0 || z == 4) && x % 3 != 2 ? 10 : 0;
					  }
					  if (z != 0 && z != 4)
					  {
						  return 0;
					  }
					  return dx * dx + (y - 1) * (y - 1) >= 39 ? 10 : 0;
				  }));
		b.emplace("spire", build({7, 23, 7}, {3, 0, 3}, [](int x, int y, int z) {
					  const int r = std::max(std::abs(x - 3), std::abs(z - 3));
					  if (y <= 2 || y == 16)
					  {
						  return r <= 3 ? 10 : 0;
					  }
					  if (y >= 17)
					  {
						  return r <= std::max(0, 2 - (y - 17) / 2) ? 11 : 0;
					  }
					  return r <= 2 && (r <= 1 || x % 2 == 1) ? 10 : 0;
				  }));
		b.emplace("buried", build({9, 12, 5}, {4, 5, 2}, [](int x, int y, int z) {
					  return (x <= 1 || x >= 7 || y >= 9) && (z == 1 || z == 2 || z == 3) ? (y == 10 ? 11 : 10) : 0;
				  }));
		return b;
	}

	struct Shot
	{
		std::map<std::string, std::vector<Distribution::Rule>> rules;
		spk::Vector3 camera{31, 53, 39}, target{0, 32, 0};
		int minX = -2, maxX = 2, minZ = -2, maxZ = 2;
		bool blend = false, rough = false;
	};
	inline Shot shot(SceneType type)
	{
		Shot s;
		const auto prefabs = assets();
		std::uint64_t nextRuleId = 0;
		auto add = [&](std::string asset, std::uint32_t spacing, spk::Vector2Int offset = {}, std::string biome = "first") -> auto & {
			auto &r = s.rules[biome].emplace_back();
			r.id = ++nextRuleId;
			r.choices = {{prefabs.at(asset), 1}};
			r.spacing = {spacing, spacing};
			r.offset = offset;
			r.rotations = {H::XPositive};
			return r;
		};
		switch (type)
		{
		case SceneType::Forest:
			add("fir", 12).jitter = {3, 3};
			s.camera = {39, 58, 49};
			break;
		case SceneType::Transition:
		case SceneType::Landscape:
			s.blend = true;
			s.rough = type == SceneType::Landscape;
			add("fir", 9, {}, "first").jitter = {2, 2};
			add("cairn", 9, {}, "second").jitter = {1, 2};
			add("spire", 19, {}, "third");
			s.camera = {48, 69, 62};
			s.target = {0, 23, 0};
			break;
		case SceneType::Hall:
			add("hall", 128);
			s.camera = {27, 48, 32};
			break;
		case SceneType::Viaduct:
			add("viaduct", 128, {-16, 0});
			s.camera = {27, 46, 37};
			break;
		case SceneType::Negative:
			add("hall", 128, {-16, -16});
			s.target = {-16, 32, -16};
			s.camera = {9, 48, 14};
			break;
		case SceneType::Vertical:
			add("spire", 128);
			s.target = {0, 38, 0};
			s.camera = {20, 48, 27};
			break;
		case SceneType::Buried:
			add("buried", 128);
			s.target = {0, 31, 0};
			s.camera = {13, 40, 18};
			break;
		case SceneType::Rotations:
			for (unsigned i = 0; i < 4; ++i)
			{
				add("hall", 256, {i % 2 ? 15 : -15, i / 2 ? 15 : -15}).rotations = {static_cast<H>(90 * i)};
			}
			s.camera = {44, 69, 57};
			break;
		case SceneType::Priority:
			add("hall", 128);
			add("viaduct", 128, {-15, 1});
			s.camera = {23, 48, 36};
			break;
		case SceneType::Outside:
			add("viaduct", 128);
			s.minX = 1;
			s.maxX = 2;
			s.minZ = -1;
			s.maxZ = 0;
			s.camera = {42, 48, 24};
			s.target = {26, 33, 0};
			break;
		case SceneType::Shadows:
			add("spire", 128);
			add("fir", 128, {8, 6});
			add("cairn", 128, {-5, 3});
			s.camera = {23, 51, 31};
			break;
		}
		return s;
	}
}
