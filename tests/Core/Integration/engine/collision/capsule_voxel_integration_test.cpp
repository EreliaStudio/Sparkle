#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>

#include "../../../../Common/engine/collision/capsule_terrain_fixture.hpp"
#include "../../../../Common/engine/collision/mesh_fixtures.hpp"
#include "core/context/update_context.hpp"
#include "engine/physics/physics_component3d.hpp"
#include "engine/physics/physics_system3d.hpp"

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
		MeshCollider &collider = sparkle_test::collision::addPhysicalMesh(player, sparkle_test::collision::Capsule{});
		PhysicsComponent3D &physics = player.addComponent<PhysicsComponent3D>();

		CapsuleScene(Layout layout, Vector3 start, bool secondChunk = false, float radius = 0.35f, float halfSegmentLength = 0.6f)
		{
			terrain.add({0, 0, 0}, layout);
			if (secondChunk)
			{
				terrain.add({1, 0, 0}, layout);
			}
			terrain.attach<TCollider>(engine, PhysicsComponent3D::PhysicsMask);
			collider.bind(sparkle_test::collision::Capsule{{}, radius, halfSegmentLength});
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
	}

	template <typename TCollider>
	void CapsuleCanMoveAwayFromTouchingWall()
	{
		CapsuleScene<TCollider> scene(Layout::Wall, {5.65f, 2.1f, 3.5f});
		scene.physics.setVelocity({-2, 0, 0});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, 3.65f, 1e-3f);
		EXPECT_NEAR(scene.physics.velocity().x, -2, 1e-4f);
	}

	template <typename TCollider>
	void CrossesAdjacentFlatChunks()
	{
		CapsuleScene<TCollider> scene(Layout::Flat, {6.5f, 2.1f, 3.5f}, true);
		scene.physics.setVelocity({4, 0, 0});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, 10.5f, 1e-3f);
	}

	template <typename TCollider>
	void DownwardMovementStopsAtFloor()
	{
		CapsuleScene<TCollider> scene(Layout::Flat, {3.5f, 3.5f, 3.5f});
		scene.physics.setVelocity({0, -5, 0});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().y, 1.95f, 1e-3f);
		EXPECT_NEAR(scene.physics.velocity().y, 0, 1e-4f);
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
			EXPECT_GT(scene.system.statistics().casts, 0u);
		}
	}

	template <typename TCollider>
	void exerciseMotionCase(const MotionCase &test)
	{
		SCOPED_TRACE(test.name);
		CapsuleScene<TCollider> scene(test.layout, test.start, test.adjacentChunk, test.radius, test.halfSegmentLength);
		scene.physics.setVelocity(test.velocity);
		const auto delta = std::chrono::milliseconds(50);
		for (int i = 0; i < 41; ++i)
		{
			UpdateContext context{delta * (i + 1), delta};
			scene.engine.updateState(context);
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				const float low = (std::min)(test.start.data[axis], test.expectedPosition.data[axis]);
				const float high = (std::max)(test.start.data[axis], test.expectedPosition.data[axis]);
				EXPECT_GE(scene.player.transform().position().data[axis], low - 1e-3f);
				EXPECT_LE(scene.player.transform().position().data[axis], high + 1e-3f);
			}
		}
		for (std::size_t axis = 0; axis < 3; ++axis)
		{
			EXPECT_NEAR(scene.player.transform().position().data[axis], test.expectedPosition.data[axis], 1e-3f);
			EXPECT_NEAR(scene.physics.velocity().data[axis], test.expectedVelocity.data[axis], 1e-4f);
		}
	}

	template <typename TCollider>
	void RoundedFaceContactDoesNotGenerateReverseVelocity()
	{
		// The exact sphere center 6 - radius is not representable in
		// float. Rounding places the sphere 1.19e-7 units into the wall.
		// This is physical contact, not a blocking edge during gliding.
		constexpr float radius = 0.6f;
		constexpr float x = 6.0f - radius;
		ASSERT_GT(static_cast<double>(x) + radius, 6.0);
		CapsuleScene<TCollider> scene(Layout::Wall, {x, 2.1f, 3.5f}, false, radius, 0.0f);
		scene.physics.setVelocity({0, 0, 1.25f});
		scene.tick();
		EXPECT_NEAR(scene.player.transform().position().x, x, 1e-3f);
		EXPECT_NEAR(scene.player.transform().position().z, 4.75f, 1e-3f);
		EXPECT_EQ(scene.physics.velocity().x, 0.0f);
		EXPECT_NEAR(scene.physics.velocity().z, 1.25f, 1e-4f);
	}

	TEST(CapsuleVoxelIntegrationTest, RoundedFaceContactDoesNotGenerateReverseVelocity)
	{
		RoundedFaceContactDoesNotGenerateReverseVelocity<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, RoundedFaceContactDoesNotGenerateReverseVelocity)
	{
		RoundedFaceContactDoesNotGenerateReverseVelocity<ChunkCollider>();
	}

	template <typename TCollider>
	void RoundedWallContactAndRealPenetrationRemainDistinct()
	{
		constexpr float radius = 0.35f;
		constexpr float boundary = 6.0f - radius;
		CapsuleScene<TCollider> scene(Layout::Wall, {boundary, 2.1f, 3.5f});
		const auto resting = scene.player.transform().position();
		for (int tick = 0; tick < 3; ++tick)
		{
			scene.tick();
			EXPECT_EQ(scene.player.transform().position(), resting);
			EXPECT_EQ(scene.system.statistics().penetrationCorrections, 0u);
		}
		scene.player.transform().place({boundary + 0.02f, 2.1f, 3.5f});
		scene.tick();
		EXPECT_GT(scene.system.statistics().penetrationCorrections, 0u);
		EXPECT_NEAR(scene.player.transform().position().x, boundary, 1e-3f);
	}

	TEST(CapsuleVoxelIntegrationTest, RoundedWallContactAndRealPenetrationRemainDistinct)
	{
		RoundedWallContactAndRealPenetrationRemainDistinct<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, RoundedWallContactAndRealPenetrationRemainDistinct)
	{
		RoundedWallContactAndRealPenetrationRemainDistinct<ChunkCollider>();
	}

	template <typename TCollider>
	void variedCapsuleDimensionsAndSpeed()
	{
		for (const float radius : {0.15f, 0.35f, 0.6f})
		{
			for (const float half : {0.0f, 0.3f, 0.45f})
			{
				for (const float speed : {4.0f, 20.0f, 100.0f})
				{
					for (const float tangent : {-1.25f, 1.25f})
					{
						SCOPED_TRACE(::testing::Message() << radius << " " << half << " " << speed << " " << tangent);
						CapsuleScene<TCollider> scene(Layout::Wall, {1.5f, 2.1f, 3.5f}, false, radius, half);
						scene.physics.setVelocity({speed, 0, tangent});
						scene.tick();
						const float boundary = 6 - radius;
						const float destination = 1.5f + speed;
						EXPECT_NEAR(scene.player.transform().position().x, (std::min)(boundary, destination), 1e-3f);
						EXPECT_NEAR(scene.player.transform().position().z, 3.5f + tangent, 1e-3f);
						EXPECT_NEAR(scene.physics.velocity().x, destination >= boundary ? 0 : speed, 1e-4f);
						EXPECT_NEAR(scene.physics.velocity().z, tangent, 1e-4f);
					}
				}
			}
		}
	}

	TEST(CapsuleVoxelIntegrationTest, ExtendedFixedTickMotion)
	{
		for (const auto &test : motionCases)
		{
			exerciseMotionCase<MeshCollider>(test);
		}
	}

	TEST(ChunkColliderPhysicsIntegrationTest, ExtendedFixedTickMotion)
	{
		for (const auto &test : motionCases)
		{
			exerciseMotionCase<ChunkCollider>(test);
		}
	}

	TEST(CapsuleVoxelIntegrationTest, VariedCapsuleDimensionsAndSpeed)
	{
		variedCapsuleDimensionsAndSpeed<MeshCollider>();
	}

	TEST(ChunkColliderPhysicsIntegrationTest, VariedCapsuleDimensionsAndSpeed)
	{
		variedCapsuleDimensionsAndSpeed<ChunkCollider>();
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
