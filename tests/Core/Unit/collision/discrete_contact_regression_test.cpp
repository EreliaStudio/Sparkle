#include <gtest/gtest.h>

#include <random>

#include "../../../Common/collision/mesh_fixtures.hpp"
#include "../../../Common/collision/shape_cast_oracles.hpp"
#include "collision/mesh_collider.hpp"
#include "engine/engine_headless.hpp"

namespace
{
	using namespace spk;
	using namespace sparkle_test::collision;

	TEST(DiscreteContactRegressionTest, RotatedBoxesMatchIndependentSAT)
	{
		EngineHeadless engine;
		Entity3D first("first"), second("second");
		auto &a = sparkle_test::collision::addMesh(first, sparkle_test::collision::Box{});
		auto &b = sparkle_test::collision::addMesh(second, sparkle_test::collision::Box{});
		const sparkle_test::collision::Box sa{{}, {1, 2, 1}}, sb{{}, {2, 1, 1}};
		a.bind(sparkle_test::collision::Box{{}, sa.size});
		b.bind(sparkle_test::collision::Box{{}, sb.size});
		engine.addEntity(&first);
		engine.addEntity(&second);
		std::mt19937 random(0x73ac7u);
		for (int i = 0; i < 1024; ++i)
		{
			SCOPED_TRACE(i);
			const float x = static_cast<float>(static_cast<int>(random() % 65) - 32) / 16;
			const float y = static_cast<float>(static_cast<int>(random() % 65) - 32) / 16;
			first.transform().setEulerRotation({0, 0, static_cast<float>(random() % 360)});
			second.transform().setEulerRotation({0, 0, static_cast<float>(random() % 360)});
			second.transform().place({x, y, 0});
			const bool expected = planarBoxSweep(sa, first.transform().modelMatrix(), sb, second.transform().modelMatrix(), {}).has_value();
			EXPECT_EQ(a.collisionContactCount(), static_cast<std::size_t>(expected));
			EXPECT_EQ(b.collisionContactCount(), static_cast<std::size_t>(expected));
		}
	}

	TEST(DiscreteContactRegressionTest, ConcaveOpeningAndReversedWinding)
	{
		for (const bool reversed : {false, true})
		{
			EngineHeadless engine;
			Entity3D wall("wall"), probe("probe");
			auto &mesh = wall.addComponent<MeshCollider>();
			auto &sphere = sparkle_test::collision::addMesh(probe, sparkle_test::collision::Sphere{});
			mesh.bind(wallWithOpening(reversed));
			sphere.bind(sparkle_test::collision::Sphere{{}, 0.25f});
			engine.addEntity(&wall);
			engine.addEntity(&probe);
			for (const float y : {-2.0f, -0.5f, 0.0f, 0.5f, 2.0f})
			{
				probe.transform().place({0, y, 0});
				const bool expected = std::abs(y) >= 1;
				EXPECT_EQ(mesh.aabbContactCount(), 1u);
				EXPECT_EQ(mesh.collisionContactCount(), static_cast<std::size_t>(expected));
				EXPECT_EQ(sphere.collisionContactCount(), static_cast<std::size_t>(expected));
			}
		}
	}

	TEST(DiscreteContactRegressionTest, MeshSeamDoesNotDuplicateColliderEvents)
	{
		EngineHeadless engine;
		Entity3D wall("wall"), probe("probe");
		auto &mesh = wall.addComponent<MeshCollider>();
		auto &sphere = sparkle_test::collision::addMesh(probe, sparkle_test::collision::Sphere{});
		mesh.bind(wallWithOpening());
		probe.transform().place({2, -2, 0});
		engine.addEntity(&wall);
		engine.addEntity(&probe);
		int enters = 0, exits = 0;
		auto enter = sphere.OnContact().subscribe(spk::Collision::Status::Entry, [&](const CollisionHit &) {
			++enters;
		});
		auto exit = sphere.OnContact().subscribe(spk::Collision::Status::Exit, [&](const CollisionHit &) {
			++exits;
		});
		for (const float y : {-2.5f, -2.0f, -1.5f})
		{
			probe.transform().place({0, y, 0});
			EXPECT_EQ(mesh.collisionContactCount(), 1u);
			EXPECT_EQ(sphere.collisionContactCount(), 1u);
			EXPECT_EQ(enters, 1);
			EXPECT_EQ(exits, 0);
		}
		probe.transform().place({0, 0, 0});
		EXPECT_EQ(exits, 1);
		EXPECT_EQ(mesh.collisionContactCount(), 0u);
	}

	TEST(DiscreteContactRegressionTest, SignedScaleMeshStillUsesSurfaceGeometry)
	{
		EngineHeadless engine;
		Entity3D wall("wall"), probe("probe");
		auto &mesh = wall.addComponent<MeshCollider>();
		auto &sphere = sparkle_test::collision::addMesh(probe, sparkle_test::collision::Sphere{});
		mesh.bind(wallWithOpening());
		wall.transform().rescale({-2, 2, 0.5f});
		sphere.bind(sparkle_test::collision::Sphere{{}, 0.25f});
		engine.addEntity(&wall);
		engine.addEntity(&probe);
		probe.transform().place({0, 1, 0});
		EXPECT_EQ(mesh.aabbContactCount(), 1u);
		EXPECT_EQ(sphere.collisionContactCount(), 0u);
		probe.transform().place({0, 4, 0});
		EXPECT_EQ(mesh.collisionContactCount(), 1u);
		EXPECT_EQ(sphere.collisionContactCount(), 1u);
	}

	TEST(DiscreteContactRegressionTest, GeneralThreeDimensionalBoxesMatchSAT)
	{
		EngineHeadless engine;
		Entity3D parent("parent"), first("first", &parent), second("second");
		auto &a = sparkle_test::collision::addMesh(first, sparkle_test::collision::Box{});
		auto &b = sparkle_test::collision::addMesh(second, sparkle_test::collision::Box{});
		const sparkle_test::collision::Box sa{{}, {1, 2, 1}}, sb{{}, {2, 1, 1}};
		a.bind(sparkle_test::collision::Box{{}, sa.size});
		b.bind(sparkle_test::collision::Box{{}, sb.size});
		parent.transform().rescale({1.5f, 0.5f, 2});
		second.transform().rescale({-1, 2, 0.75f});
		engine.addEntity(&parent);
		engine.addEntity(&second);
		std::mt19937 random(0xa7715u);
		const auto coordinate = [&] {
			return static_cast<float>(static_cast<int>(random() % 129) - 64) / 16;
		};
		const auto angle = [&] {
			return static_cast<float>(random() % 360);
		};
		for (int i = 0; i < 512; ++i)
		{
			SCOPED_TRACE(i);
			first.transform().setEulerRotation({angle(), angle(), angle()});
			second.transform().setEulerRotation({angle(), angle(), angle()});
			second.transform().place({coordinate(), coordinate(), coordinate()});
			const bool expected = affineBoxSweep(sa, first.transform().modelMatrix(), sb, second.transform().modelMatrix(), {}).has_value();
			EXPECT_EQ(a.collisionContactCount(), static_cast<std::size_t>(expected));
			EXPECT_EQ(b.collisionContactCount(), static_cast<std::size_t>(expected));
		}
	}
}
