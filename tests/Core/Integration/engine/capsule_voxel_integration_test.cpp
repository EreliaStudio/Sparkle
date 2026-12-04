#include <gtest/gtest.h>

#include <chrono>

#include "../../../Common/collision/capsule_terrain_fixture.hpp"
#include "collision/capsule_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_system3d.hpp"

namespace
{
	using namespace spk;
	using namespace sparkle_test::capsule_terrain;

	template <typename TCollider>
	struct CapsuleScene
	{
		EngineHeadless engine;
		Terrain terrain;
		Entity3D player{"capsule"};
		PhysicsSystem3D &system = engine.addSystem<PhysicsSystem3D>();
		CapsuleCollider &collider = player.addComponent<CapsuleCollider>();
		PhysicsComponent3D &physics = player.addComponent<PhysicsComponent3D>();

		CapsuleScene(Layout layout, Vector3 start, bool secondChunk = false)
		{
			terrain.add({0, 0, 0}, layout);
			if (secondChunk)
			{
				terrain.add({1, 0, 0}, layout);
			}
			terrain.attach<TCollider>(engine);
			collider.setRadius(0.35f);
			collider.setHalfSegmentLength(0.6f);
			player.transform().place(start);
			engine.addEntity(&player);
		}

		void tick()
		{
			const auto delta = std::chrono::seconds(1);
			UpdateContext context{delta, delta};
			engine.updateState(context);
		}
	};

	template <typename TCollider>
	void FrontalWallStopsCapsule()
	{
		CapsuleScene<TCollider> scene(Layout::Wall, {1.5f, 2.1f, 3.5f});
		scene.physics.setVelocity({8, 0, 0});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, 5.65f, 1e-3f);
		EXPECT_NEAR(scene.physics.velocity().x, 0, 1e-4f);
		EXPECT_GT(scene.system.statistics().casts, 0u);
		EXPECT_EQ(scene.collider.penetrationCount(), 0u);
	}

	template <typename TCollider>
	void ObliqueWallAllowsTangentialMotion()
	{
		CapsuleScene<TCollider> scene(Layout::Corridor, {3.5f, 2.1f, 2.5f});
		scene.physics.setVelocity({4, 0, 2});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, 5.65f, 1e-3f);
		EXPECT_NEAR(scene.player.transform().position().z, 4.5f, 1e-3f);
		EXPECT_NEAR(scene.physics.velocity().x, 0, 1e-4f);
		EXPECT_NEAR(scene.physics.velocity().z, 2, 1e-4f);
		EXPECT_EQ(scene.collider.penetrationCount(), 0u);
	}

	template <typename TCollider>
	void SlidesAlongExistingWallThenStopsAtAnotherWallInSameMesh()
	{
		CapsuleScene<TCollider> scene(Layout::Corridor, {5.65f, 2.1f, 3.5f});
		scene.physics.setVelocity({0, 0, 2});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, 5.65f, 1e-3f);
		EXPECT_NEAR(scene.player.transform().position().z, 5.5f, 1e-3f);
		EXPECT_NEAR(scene.physics.velocity().z, 2, 1e-4f);
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, 5.65f, 1e-3f);
		EXPECT_NEAR(scene.player.transform().position().z, 6.65f, 1e-3f);
		EXPECT_NEAR(scene.physics.velocity().z, 0, 1e-4f);
		EXPECT_EQ(scene.collider.penetrationCount(), 0u);
	}

	template <typename TCollider>
	void CapsuleCanMoveAwayFromTouchingWall()
	{
		CapsuleScene<TCollider> scene(Layout::Wall, {5.65f, 2.1f, 3.5f});
		scene.physics.setVelocity({-2, 0, 0});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, 3.65f, 1e-3f);
		EXPECT_NEAR(scene.physics.velocity().x, -2, 1e-4f);
		EXPECT_EQ(scene.collider.penetrationCount(), 0u);
	}

	template <typename TCollider>
	void CrossesAdjacentFlatChunks()
	{
		CapsuleScene<TCollider> scene(Layout::Flat, {6.5f, 2.1f, 3.5f}, true);
		scene.physics.setVelocity({4, 0, 0});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, 10.5f, 1e-3f);
		EXPECT_EQ(scene.collider.penetrationCount(), 0u);
	}

	template <typename TCollider>
	void DownwardMovementStopsAtFloor()
	{
		CapsuleScene<TCollider> scene(Layout::Flat, {3.5f, 3.5f, 3.5f});
		scene.physics.setVelocity({0, -5, 0});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().y, 1.95f, 1e-3f);
		EXPECT_NEAR(scene.physics.velocity().y, 0, 1e-4f);
		EXPECT_EQ(scene.collider.penetrationCount(), 0u);
	}

	template <typename TCollider>
	void SlopeAndStairAreNotTraversedAsAir()
	{
		for (const auto layout : {Layout::Slope, Layout::Stair})
		{
			CapsuleScene<TCollider> scene(layout, {4.5f, 3.5f, 3.5f});
			scene.physics.setVelocity({0, -2, 0});
			scene.tick();
			EXPECT_GT(scene.player.transform().position().y, 1.95f);
			EXPECT_EQ(scene.collider.penetrationCount(), 0u);
			EXPECT_GT(scene.system.statistics().casts, 0u);
		}
	}

	TEST(CapsuleVoxelIntegrationTest, FrontalWallStopsCapsule)
	{
		FrontalWallStopsCapsule<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, FrontalWallStopsCapsule)
	{
		FrontalWallStopsCapsule<ChunkCollider>();
	}

	TEST(CapsuleVoxelIntegrationTest, ObliqueWallAllowsTangentialMotion)
	{
		ObliqueWallAllowsTangentialMotion<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, ObliqueWallAllowsTangentialMotion)
	{
		ObliqueWallAllowsTangentialMotion<ChunkCollider>();
	}

	TEST(CapsuleVoxelIntegrationTest, SlidesAlongExistingWallThenStopsAtAnotherWallInSameMesh)
	{
		SlidesAlongExistingWallThenStopsAtAnotherWallInSameMesh<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, SlidesAlongExistingWallThenStopsAtAnotherWallInSameMesh)
	{
		SlidesAlongExistingWallThenStopsAtAnotherWallInSameMesh<ChunkCollider>();
	}

	TEST(CapsuleVoxelIntegrationTest, CapsuleCanMoveAwayFromTouchingWall)
	{
		CapsuleCanMoveAwayFromTouchingWall<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, CapsuleCanMoveAwayFromTouchingWall)
	{
		CapsuleCanMoveAwayFromTouchingWall<ChunkCollider>();
	}

	TEST(CapsuleVoxelIntegrationTest, CrossesAdjacentFlatChunks)
	{
		CrossesAdjacentFlatChunks<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, CrossesAdjacentFlatChunks)
	{
		CrossesAdjacentFlatChunks<ChunkCollider>();
	}

	TEST(CapsuleVoxelIntegrationTest, DownwardMovementStopsAtFloor)
	{
		DownwardMovementStopsAtFloor<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, DownwardMovementStopsAtFloor)
	{
		DownwardMovementStopsAtFloor<ChunkCollider>();
	}

	TEST(CapsuleVoxelIntegrationTest, SlopeAndStairAreNotTraversedAsAir)
	{
		SlopeAndStairAreNotTraversedAsAir<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, SlopeAndStairAreNotTraversedAsAir)
	{
		SlopeAndStairAreNotTraversedAsAir<ChunkCollider>();
	}
}
