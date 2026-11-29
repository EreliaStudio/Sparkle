#include "voxel/prefab.hpp"
#include <gtest/gtest.h>
#include <random>

namespace
{
	using namespace spk::Voxel;
	using Position = spk::World::ChunkWorldCoordinate;
	using H = Shape::HorizontalOrientation;
	using V = Shape::VerticalOrientation;

	TEST(PrefabTest, RegistrySnapshotsKeepValuesAndExternalAnchorsAlive)
	{
		Volume::Builder geometry({1, 1, 1});
		geometry.set({}, 23);
		Prefab::Builder builder(geometry.build());
		builder.setAnchor({-5, 2, 7});
		Prefab::Registry::Builder definitions;
		definitions.add("arch", builder.build());
		const auto snapshot = definitions.build();
		EXPECT_THROW(definitions.add("arch", builder.build()), spk::Exception);
		EXPECT_THROW(definitions.add("", builder.build()), spk::Exception);
		definitions.add("bridge", builder.build());
		EXPECT_EQ(snapshot.size(), 1u);
		EXPECT_EQ(snapshot.tryGet("bridge"), nullptr);
		EXPECT_THROW((void)snapshot.at("bridge"), spk::Exception);
		const auto copy = snapshot;
		EXPECT_EQ(copy.tryGet("arch"), snapshot.tryGet("arch"));
		EXPECT_EQ(copy["arch"].anchor(), (spk::Vector3Int{-5, 2, 7}));
		EXPECT_EQ(copy["arch"].volume().idAt({}), 23u);
	}

	TEST(PrefabTest, ClippedPlacementMatchesForwardScatterAcrossRotationsAndChunks)
	{
		std::mt19937 rng(9812);
		for (int iteration = 0; iteration < 240; ++iteration)
		{
			const auto sample = [&](int range) {
				return static_cast<int>(rng() % range);
			};
			Volume::Builder input({7, 5, 3});
			for (unsigned z = 0; z < 3; ++z)
			{
				for (unsigned y = 0; y < 5; ++y)
				{
					for (unsigned x = 0; x < 7; ++x)
					{
						input.set({x, y, z}, sample(5), static_cast<H>(90 * sample(4)), static_cast<V>(sample(2)));
					}
				}
			}
			const auto geometry = input.build();
			Prefab::Builder asset(geometry);
			const spk::Vector3Int anchor{sample(12) - 3, sample(9) - 3, sample(9) - 3};
			asset.setAnchor(anchor);
			const Position offset{sample(14) - 8, sample(10) - 5, sample(12) - 6};
			const Position origin{-4, -3, -2};
			const int turn = iteration % 4;
			Volume::Builder actual({4, 7, 6});
			for (unsigned z = 0; z < 6; ++z)
			{
				for (unsigned y = 0; y < 7; ++y)
				{
					for (unsigned x = 0; x < 4; ++x)
					{
						actual.set({x, y, z}, sample(4), H::ZPositive, V::YNegative);
					}
				}
			}
			auto expected = actual;
			Prefab::Placement{asset.build(), offset, static_cast<H>(turn * 90)}.apply(actual, origin);
			for (int z = 0; z < 3; ++z)
			{
				for (int y = 0; y < 5; ++y)
				{
					for (int x = 0; x < 7; ++x)
					{
						int dx = x - anchor.x, dz = z - anchor.z;
						for (int i = 0; i < turn; ++i)
						{
							const int old = dx;
							dx = dz;
							dz = -old;
						}
						const Position dest = offset - origin + Position{dx, y - anchor.y, dz};
						if (dest.x < 0 || dest.y < 0 || dest.z < 0 || dest.x >= 4 || dest.y >= 7 || dest.z >= 6)
						{
							continue;
						}
						const spk::Vector3UInt target(dest);
						const auto word = geometry.atRaw({unsigned(x), unsigned(y), unsigned(z)});
						const auto id = word >> 3;
						if (id > expected.idAt(target))
						{
							expected.set(target, id, static_cast<H>(((word + turn) & 3) * 90), static_cast<V>((word >> 2) & 1));
						}
					}
				}
			}
			for (unsigned z = 0; z < 6; ++z)
			{
				for (unsigned y = 0; y < 7; ++y)
				{
					for (unsigned x = 0; x < 4; ++x)
					{
						ASSERT_EQ(actual.atRaw({x, y, z}), expected.atRaw({x, y, z})) << iteration;
					}
				}
			}
		}
	}

	TEST(PrefabTest, HighestIdWinsAndFirstEqualOrientationSurvives)
	{
		Volume::Builder geometry({1, 1, 1});
		geometry.set({}, 7, H::ZNegative, V::YNegative);
		auto asset = Prefab::Builder(geometry.build()).build();
		Volume::Builder target({1, 1, 1});
		Prefab::Placement{asset, {}, H::XNegative}.apply(target, {});
		Prefab::Placement{asset, {}, H::XPositive}.apply(target, {});
		EXPECT_EQ(target.atRaw({}), PackedCell::encode(7, H::ZPositive, V::YNegative));
		target.set({}, 7);
		Prefab::Placement{asset, {}, H::XNegative}.apply(target, {});
		EXPECT_EQ(target.atRaw({}), PackedCell::encode(7, H::XPositive, V::YPositive));
	}

	TEST(PrefabTest, RejectsUnrepresentableFootprint)
	{
		auto asset = Prefab::Builder(Volume::Builder({2, 1, 1}).build()).build();
		Volume::Builder target({2, 1, 1});
		const Prefab::Placement edge{asset, {std::numeric_limits<std::int64_t>::max(), 0, 0}};
		EXPECT_THROW(edge.apply(target, {}), spk::Exception);
	}
}
