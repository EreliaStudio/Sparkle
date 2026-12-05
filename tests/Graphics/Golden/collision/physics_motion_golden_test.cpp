#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "../../../Common/collision/capsule_terrain_fixture.hpp"
#ifdef SPARKLE_ENABLE_JOLT_COMPARISON
#include "../../../Common/collision/jolt_reference.hpp"
#include "../../../Common/collision/voxel_mesh_comparison_fixture.hpp"
#include "system/services.hpp"
#endif
#include "collision/box_collider.hpp"
#include "collision/capsule_collider.hpp"
#include "collision/chunk_collider.hpp"
#include "collision/mesh_collider.hpp"
#include "collision/sphere_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_constants.hpp"
#include "engine/physics_system3d.hpp"
#include "light/directional.hpp"
#include "primitive3d/mesh.hpp"
#include "rendering/command/draw_engine_view_command.hpp"
#include "rendering/command/viewport_uniform_render_command.hpp"
#include "rendering/engine/camera_component3d.hpp"
#include "rendering/engine/color_mesh_3d_renderer.hpp"
#include "rendering/engine/engine.hpp"
#include "sparkle_test/gif_comparison.hpp"
#include "sparkle_test/open_gl_test_context.hpp"
#include "sparkle_test/paths.hpp"

namespace
{
	using namespace spk;
	constexpr Vector2UInt ImageSize{320, 240};
	constexpr RGB Gray{0.48f, 0.48f, 0.48f};
	constexpr RGB Blue{0.05f, 0.4f, 1};
	constexpr RGB Green{0.12f, 0.84f, 0.24f};
	constexpr RGB Orange{1, 0.5f, 0.05f};
	constexpr RGB Red{1, 0.06f, 0.08f};

	class Scene
	{
	private:
		Engine _engine;
		Entity3D _camera{"camera"};
		Entity3D _light{"light"};
		std::vector<std::unique_ptr<Entity3D>> _bodies;
		EngineView *_view = nullptr;

		Entity3D &add(Vector3 position, Mesh3D mesh)
		{
			auto body = std::make_unique<Entity3D>("physics body");
			body->transform().place(position);
			auto &renderer = body->addComponent<ColorMesh3DRenderer>();
			renderer.bind(std::move(mesh));
			renderer.setColor(Gray);
			_engine.addEntity(body.get());
			_bodies.push_back(std::move(body));
			return *_bodies.back();
		}

		sparkle_test::FramebufferImage capture(const Entity3D *comparisonBody = nullptr, RGB comparisonColor = Blue)
		{
			// Use committed collision channel state, never a visual-only oracle.
			for (const auto &body : _bodies)
			{
				auto *renderer = body->getComponent<ColorMesh3DRenderer>();
				if (renderer == nullptr)
				{
					continue;
				}
				bool physical = false;
				for (const Entity *entity = body.get(); entity != nullptr; entity = entity->parent())
				{
					const auto *component = entity->getComponent<PhysicsComponent3D>();
					physical = physical || (component != nullptr && component->isEffectivelyActive());
				}
				bool bounds = false, contact = false, penetration = false;
				for (const auto *collider : body->getComponents<Collider>())
				{
					bounds = bounds || collider->aabbContactCount() != 0;
					contact = contact || collider->contactCount() != 0;
					penetration = penetration || collider->penetrationCount() != 0;
				}
				renderer->setColor(comparisonBody != nullptr ? (body.get() == comparisonBody ? comparisonColor : Gray) : (!physical ? Gray : (penetration ? Red : (contact ? Green : (bounds ? Orange : Blue)))));
			}
			auto &gl = sparkle_test::OpenGLTestContext::instance();
			gl.reset(ImageSize);
			_engine.refreshRenderSnapshot();
			const auto snapshot = _engine.latestRenderSnapshot();
			if (!snapshot)
			{
				throw std::runtime_error("Missing physics render snapshot");
			}
			snapshot->execute(gl.renderContext());
			ViewportUniformRenderCommand({.anchor = {0, 0}, .size = ImageSize}).execute(gl.renderContext());
			DrawEngineViewCommand(_view->output(), {.anchor = {0, 0}, .size = ImageSize}).execute(gl.renderContext());
			gl.requireNoErrors();
			return gl.capture();
		}

	public:
		Scene()
		{
			_engine.addSystem<PhysicsSystem3D>();
			auto &camera = _camera.addComponent<CameraComponent3D>();
			_camera.transform().place({0, 0, 12});
			_camera.transform().setRotation(Quaternion::lookAt({0, 0, 12}, {}));
			camera.setOrthographic(-6, 6, -4.5f, 4.5f, 0.1f, 40);
			_engine.addEntity(&_camera);
			_view = &_engine.addView("physics", &camera, ImageSize);
			_view->setBackgroundColor({0.06f, 0.09f, 0.14f});
			_view->ambientLight().setColor({1, 1, 1});
			_view->ambientLight().setIntensity(0.45f);
			const Vector3 lightPosition{-4, 6, 8};
			_light.transform().place(lightPosition);
			_light.transform().setRotation(Quaternion::lookAt(lightPosition, {}));
			auto &light = _light.addComponent<Light::Directional>();
			light.setColor({1, 1, 1});
			light.setIntensity(0.85f);
			_engine.addEntity(&_light);
		}

		~Scene()
		{
			_engine.removeView("physics");
		}

		Entity3D &box(Vector3 position, Vector3 size)
		{
			auto &body = add(position, Primitive3D::boxMesh({}, size));
			body.addComponent<BoxCollider>().setSize(size);
			return body;
		}

		Entity3D &sphere(Vector3 position, float radius)
		{
			auto &body = add(position, Primitive3D::sphereMesh({}, radius));
			body.addComponent<SphereCollider>().setRadius(radius);
			return body;
		}

		Entity3D &capsule(Vector3 position, float radius, float halfSegmentLength)
		{
			auto &body = add(position, Primitive3D::capsuleMesh({}, radius, halfSegmentLength));
			auto &collider = body.addComponent<CapsuleCollider>();
			collider.setRadius(radius);
			collider.setHalfSegmentLength(halfSegmentLength);
			return body;
		}

		template <typename TCollider = MeshCollider>
		void voxelTerrain(sparkle_test::capsule_terrain::Layout layout, bool adjacentChunk = false)
		{
			sparkle_test::capsule_terrain::Terrain terrain;
			terrain.add({0, 0, 0}, layout);
			if (adjacentChunk)
			{
				terrain.add({1, 0, 0}, layout);
			}
			for (int i = 0; i < (adjacentChunk ? 2 : 1); ++i)
			{
				const auto geometry = terrain.bake({i, 0, 0});
				Mesh3D::Builder visual;
				for (const auto &vertex : geometry.opaqueMesh().vertices())
				{
					(void)visual.addVertex({vertex.position, vertex.normal});
				}
				visual.addIndices(geometry.opaqueMesh().indices());
				auto &body = add({static_cast<float>(8 * i - (adjacentChunk ? 8 : 4)), -1, -4}, std::move(visual).build());
				body.addComponent<TCollider>().bind(geometry.depthMesh());
			}
			const Vector3 eye{-9, 8, 12};
			_camera.transform().place(eye);
			_camera.transform().setRotation(Quaternion::lookAt(eye, {0, 1, 0}));
			if (adjacentChunk)
			{
				_camera.getComponent<CameraComponent3D>()->setOrthographic(-9, 9, -6.75f, 6.75f, 0.1f, 40);
			}
		}

		void voxelCamera(Vector3 eye)
		{
			_camera.transform().place(eye);
			_camera.transform().setRotation(Quaternion::lookAt(eye, {0, 1, 0}));
		}

		Entity3D &emptyBody(Vector3 position)
		{
			auto body = std::make_unique<Entity3D>("physics parent");
			body->transform().place(position);
			_engine.addEntity(body.get());
			_bodies.push_back(std::move(body));
			return *_bodies.back();
		}


#ifdef SPARKLE_ENABLE_JOLT_COMPARISON
		// The rendered collision mesh uses the original triangles. For tunnels
		// omit only occluding visual faces; the collider always binds the full mesh.
		static Mesh3D surfaceVisual(const Geometry::Mesh &geometry, bool cutaway, bool showRoof)
		{
			Mesh3D::Builder visual;
			const auto vertices = geometry.vertices();
			const auto indices = geometry.indices();
			for (std::size_t i = 0; i < indices.size(); i += 3)
			{
				const auto a = vertices[indices[i]], b = vertices[indices[i + 1]], c = vertices[indices[i + 2]];
				const Vector3 center{(a.x + b.x + c.x) / 3.f, (a.y + b.y + c.y) / 3.f, (a.z + b.z + c.z) / 3.f};
				if (cutaway && center.y > 1.f && (center.z >= 5.f || (!showRoof && center.y >= 3.f)))
				{
					continue;
				}
				auto normal = (b - a).cross(c - a);
				const auto length = normal.length();
				if (length == 0)
				{
					continue;
				}
				normal = {normal.x / static_cast<float>(length), normal.y / static_cast<float>(length), normal.z / static_cast<float>(length)};
				const auto first = visual.addVertex({a, normal});
				const auto second = visual.addVertex({b, normal});
				const auto third = visual.addVertex({c, normal});
				visual.addTriangle(first, second, third);
			}
			return std::move(visual).build();
		}

		std::vector<sparkle_test::FramebufferImage> meshCastFrames(
			const Geometry::Mesh &terrain, const Geometry::Mesh &probe, Vector3 start, Vector3 motion,
			std::optional<double> expected, bool reference, bool cutaway, bool showRoof, bool reverse, bool compound = false)
		{
			const Vector3 offset = cutaway ? Vector3{-4, -1, -4} : Vector3{};
			auto &obstacle = add(offset, surfaceVisual(terrain, cutaway, showRoof));
			obstacle.addComponent<MeshCollider>().bind(terrain);
			auto &player = add(start + offset, surfaceVisual(probe, false, false));
			auto &collider = player.addComponent<MeshCollider>();
			collider.bind(probe);
			std::optional<double> fraction;
			if (reference)
			{
				sparkle_test::jolt_reference::World world;
				world.mesh(terrain, {});
				world.optimize();
				JPH::Array<JPH::Vec3> points;
				for (const auto &vertex : probe.vertices())
				{
					points.push_back(sparkle_test::jolt_reference::vector(vertex));
				}
				const auto hull = compound ? sparkle_test::jolt_reference::forkCompound() : JPH::ConvexHullShapeSettings(points, 0.f).Create();
				if (hull.HasError())
				{
					throw std::runtime_error("Unable to create reference hull");
				}
				fraction = world.castShape(*hull.Get().GetPtr(), start, motion);
			}
			else
			{
				const auto result = services(&_engine)->shapeCast->cast(collider, {motion.x, motion.y, motion.z});
				EXPECT_TRUE(result.unresolved.empty());
				if (!result.hits.empty())
				{
					fraction = result.hits.front().geometry.time;
				}
			}
			EXPECT_EQ(fraction.has_value(), expected.has_value());
			if (fraction && expected)
			{
				EXPECT_NEAR(*fraction, *expected, reference ? 0.005 : 1e-5);
			}
			if (cutaway)
			{
				const Vector3 eye = reverse ? Vector3{9, 6, 12} : Vector3{-9, showRoof ? 2.f : 8.f, 12};
				voxelCamera(eye);
			}
			else
			{
				const Vector3 eye{-9, 11, 12};
				_camera.transform().place(eye);
				_camera.transform().setRotation(Quaternion::lookAt(eye, {-1, 0, 3}));
				_camera.getComponent<CameraComponent3D>()->setOrthographic(-7, 7, -5.25f, 5.25f, 0.1f, 40);
			}
			std::vector<sparkle_test::FramebufferImage> frames;
			for (int i = 0; i <= 40; ++i)
			{
				const double t = i / 40.0;
				const double stop = fraction.value_or(1.0);
				const auto progress = static_cast<float>((std::min)(t, stop));
				player.transform().place(start + offset + Vector3{motion.x * progress, motion.y * progress, motion.z * progress});
				frames.push_back(capture(&player, fraction && t >= stop ? Red : Blue));
			}
			EXPECT_NE(frames.front().pixels, frames.back().pixels);
			sparkle_test::OpenGLTestContext::instance().reset();
			return frames;
		}

        template <typename TCollider>
        std::vector<sparkle_test::FramebufferImage> comparisonFrames(
            const sparkle_test::capsule_terrain::MotionCase &motion, bool reference = false)
        {
            using namespace sparkle_test::capsule_terrain;
            voxelTerrain<TCollider>(motion.layout, motion.adjacentChunk);
            const Vector3 offset{motion.adjacentChunk ? -8.f : -4.f, -1, -4};
            auto &player = capsule(motion.start + offset, motion.radius, motion.halfSegmentLength);
            std::vector<sparkle_test::FramebufferImage> frames;
            const auto delta = std::chrono::milliseconds(50);
            if (reference)
            {
                sparkle_test::jolt_reference::World world;
                Terrain terrain;
                terrain.add({0, 0, 0}, motion.layout);
                if (motion.adjacentChunk)
                    terrain.add({1, 0, 0}, motion.layout);
                for (int i = 0; i < (motion.adjacentChunk ? 2 : 1); ++i)
                    world.mesh(terrain.bake({i, 0, 0}).depthMesh(), {8.f * i, 0, 0});
                const auto id = world.capsule(motion.start, motion.radius, motion.halfSegmentLength);
                world.optimize();
                world.reset(id, motion.start, motion.velocity);
                for (int i = 0; i < 41; ++i)
                {
                    player.transform().place(world.center(id) + offset);
                    frames.push_back(capture(&player));
                    world.step(0.05f);
                }
            }
            else
            {
                player.addComponent<PhysicsComponent3D>().setVelocity(motion.velocity);
                for (int i = 0; i < 41; ++i)
                {
                    frames.push_back(capture(&player));
                    UpdateContext context{delta * (i + 1), delta};
                    _engine.updateState(context);
                }
            }
            sparkle_test::OpenGLTestContext::instance().reset();
            return frames;
        }
#endif

		void record(const std::string &name, bool expectChange = true)
		{
			std::vector<sparkle_test::FramebufferImage> frames;
			const auto delta = std::chrono::milliseconds(50);
			for (int i = 0; i < 41; ++i)
			{
				frames.push_back(capture());
				UpdateContext context{delta * (i + 1), delta};
				_engine.updateState(context);
			}
			if (expectChange)
			{
				EXPECT_NE(frames.front().pixels, frames[10].pixels);
			}
			const auto category = std::filesystem::path("rendering/physics-motion");
			const auto expected = sparkle_test::expectedImagesDirectory() / category / (name + "_expected.gif");
			const auto actual = sparkle_test::freshResultFilePath(category, name + "_actual.gif");
			const auto diagnostics = sparkle_test::resultsDirectory() / category / (name + "_frames");
			sparkle_test::GifComparisonOptions options;
			options.image.rgbTolerance = 24;
			options.image.alphaTolerance = 8;
			options.maximumDifferentPixelsPerFrame = 150;
			options.frameDelayMs = 50;
			if (!std::filesystem::exists(expected))
			{
				sparkle_test::saveAnimationGif(frames, actual, options.frameDelayMs);
				ADD_FAILURE() << "Missing approved physics golden: " << expected << "; actual: " << actual;
			}
			else
			{
				const auto result = sparkle_test::compareAnimationGif(frames, expected, actual, diagnostics, options);
				EXPECT_EQ(result.expectedFrames, result.actualFrames);
				EXPECT_TRUE(result.matches) << actual;
			}
			sparkle_test::OpenGLTestContext::instance().reset();
		}
	};

	template <typename TCollider>
	void CapsuleVoxelWall(const char *name)
	{
		Scene scene;
		scene.voxelTerrain<TCollider>(sparkle_test::capsule_terrain::Layout::Wall);
		auto &capsule = scene.capsule({-2.5f, 1.1f, -0.5f}, 0.35f, 0.6f);
		capsule.addComponent<PhysicsComponent3D>().setVelocity({4, 0, 0});
		scene.record(name);
		EXPECT_NEAR(capsule.transform().position().x, 1.65f, 1e-3f);
		EXPECT_EQ(capsule.getComponent<CapsuleCollider>()->penetrationCount(), 0u);
	}

	template <typename TCollider>
	void CapsuleVoxelCorridor(const char *name)
	{
		Scene scene;
		scene.voxelTerrain<TCollider>(sparkle_test::capsule_terrain::Layout::Corridor);
		auto &capsule = scene.capsule({-0.5f, 1.1f, -1.5f}, 0.35f, 0.6f);
		capsule.addComponent<PhysicsComponent3D>().setVelocity({2, 0, 1});
		scene.record(name);
		EXPECT_NEAR(capsule.transform().position().x, 1.65f, 1e-3f);
		EXPECT_NEAR(capsule.transform().position().z, 0.55f, 1e-3f);
		EXPECT_NEAR(capsule.getComponent<PhysicsComponent3D>()->velocity().z, 1, 1e-4f);
		EXPECT_EQ(capsule.getComponent<CapsuleCollider>()->penetrationCount(), 0u);
	}

	template <typename TCollider>
	void CapsuleVoxelSlope(const char *name)
	{
		Scene scene;
		scene.voxelTerrain<TCollider>(sparkle_test::capsule_terrain::Layout::Slope);
		auto &capsule = scene.capsule({0.5f, 2.5f, -0.5f}, 0.35f, 0.6f);
		capsule.addComponent<PhysicsComponent3D>().setVelocity({0, -1, 0});
		scene.record(name);
		EXPECT_EQ(capsule.getComponent<CapsuleCollider>()->penetrationCount(), 0u);
	}

	template <typename TCollider>
	void CapsuleVoxelStair(const char *name)
	{
		Scene scene;
		scene.voxelTerrain<TCollider>(sparkle_test::capsule_terrain::Layout::Stair);
		auto &capsule = scene.capsule({0.5f, 2.5f, -0.5f}, 0.35f, 0.6f);
		capsule.addComponent<PhysicsComponent3D>().setVelocity({0, -1, 0});
		scene.record(name);
		EXPECT_EQ(capsule.getComponent<CapsuleCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelWall)
	{
		CapsuleVoxelWall<MeshCollider>("CapsuleVoxelWall");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelWall)
	{
		CapsuleVoxelWall<ChunkCollider>("ChunkColliderCapsuleVoxelWall");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelCorridor)
	{
		CapsuleVoxelCorridor<MeshCollider>("CapsuleVoxelCorridor");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelCorridor)
	{
		CapsuleVoxelCorridor<ChunkCollider>("ChunkColliderCapsuleVoxelCorridor");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelSlope)
	{
		CapsuleVoxelSlope<MeshCollider>("CapsuleVoxelSlope");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelSlope)
	{
		CapsuleVoxelSlope<ChunkCollider>("ChunkColliderCapsuleVoxelSlope");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelStair)
	{
		CapsuleVoxelStair<MeshCollider>("CapsuleVoxelStair");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelStair)
	{
		CapsuleVoxelStair<ChunkCollider>("ChunkColliderCapsuleVoxelStair");
	}

	template <typename TCollider>
	void recordMotionCase(const sparkle_test::capsule_terrain::MotionCase &test, const std::string &prefix)
	{
		Scene scene;
		scene.voxelTerrain<TCollider>(test.layout, test.adjacentChunk);
		if (test.layout == sparkle_test::capsule_terrain::Layout::Ceiling)
		{
			// View underneath the roof instead of hiding the capsule behind it.
			scene.voxelCamera({-9, 1.5f, 12});
		}
		else if (test.start.x > 7 && test.layout == sparkle_test::capsule_terrain::Layout::Wall)
		{
			// Show the back face of the wall for a reverse-direction impact.
			scene.voxelCamera({9, 8, 12});
		}
		const Vector3 origin{test.adjacentChunk ? -8.0f : -4.0f, -1, -4};
		auto &capsule = scene.capsule(test.start + origin, test.radius, test.halfSegmentLength);
		auto &physics = capsule.addComponent<PhysicsComponent3D>();
		physics.setVelocity(test.velocity);
		scene.record(prefix + test.name);
		const Vector3 expected = test.expectedPosition + origin;
		for (std::size_t axis = 0; axis < 3; ++axis)
		{
			EXPECT_NEAR(capsule.transform().position().data[axis], expected.data[axis], 1e-3f);
			EXPECT_NEAR(physics.velocity().data[axis], test.expectedVelocity.data[axis], 1e-4f);
		}
		EXPECT_EQ(capsule.getComponent<CapsuleCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelReverseWall)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[0], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelReverseWall)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[0], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelFloorGlide)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[1], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelFloorGlide)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[1], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelFallAndSlide)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[2], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelFallAndSlide)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[2], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelSimultaneousFloorAndWall)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[3], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelSimultaneousFloorAndWall)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[3], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelSimultaneousCorner)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[4], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelSimultaneousCorner)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[4], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelWallGlide)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[5], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelWallGlide)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[5], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelWallGlideIntoCorner)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[6], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelWallGlideIntoCorner)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[6], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelLeaveWall)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[7], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelLeaveWall)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[7], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelTraverseOpening)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[8], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelTraverseOpening)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[8], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelOpeningThenBackWall)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[9], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelOpeningThenBackWall)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[9], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelOpeningFrameStopsCapsule)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[10], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelOpeningFrameStopsCapsule)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[10], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelCeilingContact)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[11], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelCeilingContact)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[11], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelGlideAcrossChunkSeam)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[12], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelGlideAcrossChunkSeam)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[12], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, CapsuleVoxelFastWallImpact)
	{
		recordMotionCase<MeshCollider>(sparkle_test::capsule_terrain::motionCases[13], "CapsuleVoxel");
	}

	TEST(ChunkColliderGoldenTest, CapsuleVoxelFastWallImpact)
	{
		recordMotionCase<ChunkCollider>(sparkle_test::capsule_terrain::motionCases[13], "ChunkColliderCapsuleVoxel");
	}

	TEST(PhysicsMotionGoldenTest, FrontalStop)
	{
		Scene scene;
		auto &sphere = scene.sphere({-4, 0, 0}, 0.5f);
		scene.box({}, {0.5f, 5, 1});
		sphere.addComponent<PhysicsComponent3D>().setVelocity({5, 0, 0});
		scene.record("FrontalStop");
		EXPECT_NEAR(sphere.transform().position().x, -0.75, 1e-3);
	}

	TEST(PhysicsMotionGoldenTest, WallSlide)
	{
		Scene scene;
		auto &sphere = scene.sphere({-4, -2, 0}, 0.5f);
		scene.box({}, {0.5f, 7, 1});
		sphere.addComponent<PhysicsComponent3D>().setVelocity({4, 2, 0});
		scene.record("WallSlide");
		EXPECT_NEAR(sphere.transform().position().x, -0.75, 1e-3);
		EXPECT_GT(sphere.transform().position().y, 1.5f);
	}

	TEST(PhysicsMotionGoldenTest, OpposingDiagonals)
	{
		Scene scene;
		auto &a = scene.sphere({-4, -2, 0}, 0.5f);
		auto &b = scene.sphere({4, -2, 0}, 0.5f);
		a.addComponent<PhysicsComponent3D>().setVelocity({5, 2, 0});
		b.addComponent<PhysicsComponent3D>().setVelocity({-5, 2, 0});
		scene.record("OpposingDiagonals");
		EXPECT_NEAR(a.transform().position().x, -0.5, 1e-3);
		EXPECT_NEAR(b.transform().position().x, 0.5, 1e-3);
		EXPECT_NEAR(a.transform().position().y, b.transform().position().y, 1e-3);
	}

	TEST(PhysicsMotionGoldenTest, AngularStop)
	{
		Scene scene;
		auto &bar = scene.box({}, {4, 0.2f, 0.2f});
		scene.sphere({0, 1.5f, 0}, 0.25f);
		auto &physics = bar.addComponent<PhysicsComponent3D>();
		physics.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		scene.record("AngularStop");
		EXPECT_EQ(physics.angularVelocity(), Vector3{});
	}

	TEST(PhysicsMotionGoldenTest, CombinedMotion)
	{
		Scene scene;
		auto &bar = scene.box({-3, -1, 0}, {3, 0.25f, 0.25f});
		scene.sphere({0, 0, 0}, 0.5f);
		auto &physics = bar.addComponent<PhysicsComponent3D>();
		physics.setVelocity({3, 0, 0});
		physics.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		scene.record("CombinedMotion");
	}

	TEST(PhysicsMotionGoldenTest, MovingCapsuleStopsAtWall)
	{
		Scene scene;
		auto &capsule = scene.capsule({-4, 0, 0}, 0.4f, 0.7f);
		scene.box({}, {0.5f, 5, 1});
		capsule.addComponent<PhysicsComponent3D>().setVelocity({4, 0, 0});
		scene.record("MovingCapsuleStopsAtWall");
		EXPECT_NEAR(capsule.transform().position().x, -0.65f, 1e-3);
	}

	TEST(PhysicsMotionGoldenTest, StationaryPhysicsBodyRemainsAnObstacle)
	{
		Scene scene;
		auto &moving = scene.sphere({-4, 0, 0}, 0.5f);
		auto &fixed = scene.sphere({}, 0.5f);
		fixed.addComponent<PhysicsComponent3D>();
		moving.addComponent<PhysicsComponent3D>().setVelocity({4, 0, 0});
		scene.record("StationaryPhysicsBodyRemainsAnObstacle");
		EXPECT_NEAR(moving.transform().position().x, -1, 1e-3);
		EXPECT_EQ(fixed.transform().position(), Vector3{});
	}

	TEST(PhysicsMotionGoldenTest, TwoRotatingBodies)
	{
		Scene scene;
		auto &bar = scene.box({}, {4, 0.2f, 0.2f});
		auto &sphere = scene.sphere({0, 1.5f, 0}, 0.25f);
		auto &a = bar.addComponent<PhysicsComponent3D>();
		auto &b = sphere.addComponent<PhysicsComponent3D>();
		a.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		b.setAngularVelocity({0, 0, -1});
		scene.record("TwoRotatingBodies");
		EXPECT_EQ(a.angularVelocity(), Vector3{});
		EXPECT_NEAR(bar.transform().eulerRotation().z, std::acos(0.35 / 1.5) * 180 / std::numbers::pi, 1e-2);
	}

	TEST(PhysicsMotionGoldenTest, TwoRotatingBars)
	{
		Scene scene;
		auto &a = scene.box({-0.8f, 0, 0}, {0.2f, 2, 0.2f});
		auto &b = scene.box({0.8f, 0, 0}, {0.2f, 2, 0.2f});
		auto &pa = a.addComponent<PhysicsComponent3D>();
		auto &pb = b.addComponent<PhysicsComponent3D>();
		pa.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		pb.setAngularVelocity({0, 0, -std::numbers::pi_v<float> / 2});
		scene.record("TwoRotatingBars");
		EXPECT_TRUE(pa.angularVelocity() == Vector3{} || pb.angularVelocity() == Vector3{});
	}

	TEST(PhysicsMotionGoldenTest, InitialOverlapSeparation)
	{
		Scene scene;
		auto &a = scene.sphere({-0.3f, 0, 0}, 0.5f);
		auto &b = scene.sphere({0.3f, 0, 0}, 0.5f);
		auto &pa = a.addComponent<PhysicsComponent3D>();
		auto &pb = b.addComponent<PhysicsComponent3D>();
		pa.setVelocity({-1, 0, 0});
		pb.setVelocity({1, 0, 0});
		pa.setAngularVelocity({0, 0, 1});
		pb.setAngularVelocity({0, 0, -1});
		scene.record("InitialOverlapSeparation");
		EXPECT_LT(a.transform().position().x, -2);
		EXPECT_GT(b.transform().position().x, 2);
		EXPECT_EQ(pa.angularVelocity(), Vector3{});
		EXPECT_EQ(pb.angularVelocity(), Vector3{});
	}

	TEST(PhysicsMotionGoldenTest, ChildColliderStopsParent)
	{
		Scene scene;
		auto &parent = scene.emptyBody({-4, 0, 0});
		auto &child = scene.sphere({1, 0, 0}, 0.5f);
		child.setParent(parent);
		scene.box({}, {0.5f, 5, 1});
		auto &physics = parent.addComponent<PhysicsComponent3D>();
		physics.setVelocity({4, 0, 0});
		scene.record("ChildColliderStopsParent");
		EXPECT_NEAR(parent.transform().position().x, -1.75, 1e-3);
		EXPECT_NEAR(child.transform().position(ReferenceFrame::World).x, -0.75, 1e-3);
		EXPECT_EQ(physics.velocity(), Vector3{});
	}

	TEST(PhysicsMotionGoldenTest, StationaryPenetrationCorrection)
	{
		Scene scene;
		auto &a = scene.sphere({-0.3f, 0, 0}, 0.5f);
		auto &b = scene.sphere({0.3f, 0, 0}, 0.5f);
		a.addComponent<PhysicsComponent3D>();
		b.addComponent<PhysicsComponent3D>();
		scene.record("StationaryPenetrationCorrection");
		EXPECT_NEAR(a.transform().position().x, -0.5f, 1e-4f);
		EXPECT_NEAR(b.transform().position().x, 0.5f, 1e-4f);
	}

	TEST(PhysicsMotionGoldenTest, PenetrationChainCorrection)
	{
		Scene scene;
		scene.sphere({-1, 0, 0}, 0.5f);
		auto &a = scene.sphere({-0.4f, 0, 0}, 0.5f);
		auto &b = scene.sphere({0.7f, 0, 0}, 0.5f);
		a.addComponent<PhysicsComponent3D>();
		b.addComponent<PhysicsComponent3D>();
		scene.record("PenetrationChainCorrection");
		EXPECT_NEAR(a.transform().position().x, 0, 2e-4f);
		EXPECT_NEAR(b.transform().position().x, 1, 2e-4f);
	}

	TEST(PhysicsMotionGoldenTest, PhysicalAgainstFixedPenetration)
	{
		Scene scene;
		auto &a = scene.sphere({-0.3f, 0, 0}, 0.5f);
		auto &b = scene.sphere({0.3f, 0, 0}, 0.5f);
		a.addComponent<PhysicsComponent3D>();
		ASSERT_EQ(a.getComponent<SphereCollider>()->penetrationCount(), 1u);
		scene.record("PhysicalAgainstFixedPenetration");
		EXPECT_NEAR(a.transform().position().x, -0.7f, 1e-4f);
		EXPECT_EQ(b.transform().position(), Vector3(0.3f, 0, 0));
		EXPECT_EQ(a.getComponent<SphereCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, PenetratedBoxes)
	{
		Scene scene;
		auto &a = scene.box({-0.3f, 0, 0}, {1, 1, 1});
		auto &b = scene.box({0.3f, 0, 0}, {1, 1, 1});
		a.addComponent<PhysicsComponent3D>();
		b.addComponent<PhysicsComponent3D>();
		ASSERT_EQ(a.getComponent<BoxCollider>()->penetrationCount(), 1u);
		scene.record("PenetratedBoxes");
		EXPECT_NEAR(a.transform().position().x, -0.5f, 1e-4f);
		EXPECT_NEAR(b.transform().position().x, 0.5f, 1e-4f);
		EXPECT_EQ(a.getComponent<BoxCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, PenetratedSphereAndBox)
	{
		Scene scene;
		auto &a = scene.sphere({-0.65f, 0, 0}, 0.5f);
		scene.box({}, {1, 2, 1});
		a.addComponent<PhysicsComponent3D>();
		ASSERT_EQ(a.getComponent<SphereCollider>()->penetrationCount(), 1u);
		scene.record("PenetratedSphereAndBox");
		EXPECT_NEAR(a.transform().position().x, -1, 1e-4f);
		EXPECT_EQ(a.getComponent<SphereCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, PenetratedCapsules)
	{
		Scene scene;
		auto &a = scene.capsule({-0.25f, 0, 0}, 0.4f, 0.6f);
		auto &b = scene.capsule({0.25f, 0, 0}, 0.4f, 0.6f);
		a.addComponent<PhysicsComponent3D>();
		b.addComponent<PhysicsComponent3D>();
		ASSERT_EQ(a.getComponent<CapsuleCollider>()->penetrationCount(), 1u);
		scene.record("PenetratedCapsules");
		EXPECT_NEAR(a.transform().position().x, -0.4f, 1e-4f);
		EXPECT_NEAR(b.transform().position().x, 0.4f, 1e-4f);
		EXPECT_EQ(a.getComponent<CapsuleCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, PenetratedCapsuleAndSphere)
	{
		Scene scene;
		auto &a = scene.capsule({-0.5f, 0, 0}, 0.4f, 0.6f);
		scene.sphere({}, 0.5f);
		a.addComponent<PhysicsComponent3D>();
		ASSERT_EQ(a.getComponent<CapsuleCollider>()->penetrationCount(), 1u);
		scene.record("PenetratedCapsuleAndSphere");
		EXPECT_NEAR(a.transform().position().x, -0.9f, 1e-4f);
		EXPECT_EQ(a.getComponent<CapsuleCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, PenetrationAgainstTwoWalls)
	{
		Scene scene;
		auto &a = scene.sphere({-0.45f, -0.45f, 0}, 0.5f);
		scene.box({}, {0.5f, 6, 1});
		scene.box({}, {6, 0.5f, 1});
		a.addComponent<PhysicsComponent3D>();
		ASSERT_EQ(a.getComponent<SphereCollider>()->penetrationCount(), 2u);
		scene.record("PenetrationAgainstTwoWalls");
		EXPECT_NEAR(a.transform().position().x, -0.75f, 1e-4f);
		EXPECT_NEAR(a.transform().position().y, -0.75f, 1e-4f);
		EXPECT_EQ(a.getComponent<SphereCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, MultipleIndependentPenetrationPairs)
	{
		Scene scene;
		for (const float y : {-2.0f, 0.0f, 2.0f})
		{
			auto &a = scene.sphere({-0.3f, y, 0}, 0.5f);
			auto &b = scene.sphere({0.3f, y, 0}, 0.5f);
			a.addComponent<PhysicsComponent3D>();
			b.addComponent<PhysicsComponent3D>();
		}
		scene.record("MultipleIndependentPenetrationPairs");
	}

	TEST(PhysicsMotionGoldenTest, ImpossiblePenetrationRemainsVisible)
	{
		Scene scene;
		scene.sphere({-0.75f, 0, 0}, 0.5f);
		auto &body = scene.sphere({}, 0.5f);
		scene.sphere({0.75f, 0, 0}, 0.5f);
		body.addComponent<PhysicsComponent3D>();
		scene.record("ImpossiblePenetrationRemainsVisible", false);
		EXPECT_GT(body.getComponent<SphereCollider>()->penetrationCount(), 0u);
	}

	TEST(PhysicsMotionGoldenTest, FixedPenetrationIsNotCorrected)
	{
		Scene scene;
		auto &a = scene.sphere({-0.3f, 0, 0}, 0.5f);
		auto &b = scene.sphere({0.3f, 0, 0}, 0.5f);
		scene.record("FixedPenetrationIsNotCorrected", false);
		EXPECT_EQ(a.transform().position(), Vector3(-0.3f, 0, 0));
		EXPECT_EQ(b.transform().position(), Vector3(0.3f, 0, 0));
	}

	TEST(PhysicsMotionGoldenTest, PassiveChildPenetrationCorrectsParent)
	{
		Scene scene;
		auto &parent = scene.emptyBody({-1, 0, 0});
		auto &child = scene.sphere({1, 0, 0}, 0.5f);
		child.setParent(parent);
		scene.sphere({0.6f, 0, 0}, 0.5f);
		parent.addComponent<PhysicsComponent3D>();
		ASSERT_EQ(child.getComponent<SphereCollider>()->penetrationCount(), 1u);
		scene.record("PassiveChildPenetrationCorrectsParent");
		EXPECT_NEAR(parent.transform().position().x, -1.4f, 1e-4f);
		EXPECT_EQ(child.transform().position(), Vector3(1, 0, 0));
		EXPECT_EQ(child.getComponent<SphereCollider>()->penetrationCount(), 0u);
	}

#ifdef SPARKLE_ENABLE_JOLT_COMPARISON
    TEST(JoltComparisonGoldenTest, SharedCapsuleTerrainAnimations)
    {
        using namespace sparkle_test::capsule_terrain;
        using Frame = sparkle_test::FramebufferImage;
        std::vector<MotionCase> cases(std::begin(motionCases), std::end(motionCases));
        cases.push_back({"Wall", Layout::Wall, {1.5f, 2.1f, 3.5f}, {4, 0, 0}, {}, {}});
        cases.push_back({"Corridor", Layout::Corridor, {3.5f, 2.1f, 2.5f}, {2, 0, 1}, {}, {}});
        cases.push_back({"Slope", Layout::Slope, {4.5f, 3.5f, 3.5f}, {0, -1, 0}, {}, {}});
        cases.push_back({"Stair", Layout::Stair, {4.5f, 3.5f, 3.5f}, {0, -1, 0}, {}, {}});
        for (const auto &motion : cases)
        {
            SCOPED_TRACE(motion.name);
            std::vector<Frame> mesh, chunk, jolt;
            { Scene scene; mesh = scene.comparisonFrames<MeshCollider>(motion); }
            { Scene scene; chunk = scene.comparisonFrames<ChunkCollider>(motion); }
            { Scene scene; jolt = scene.comparisonFrames<MeshCollider>(motion, true); }
            ASSERT_EQ(mesh.size(), 41u);
            ASSERT_EQ(chunk.size(), mesh.size());
            ASSERT_EQ(jolt.size(), mesh.size());
            std::vector<Frame> combined;
            for (std::size_t frame = 0; frame < mesh.size(); ++frame)
            {
                Frame out;
                out.size = {ImageSize.x * 3u, ImageSize.y};
                const auto row = static_cast<std::size_t>(ImageSize.x) * 4;
                out.pixels.resize(row * ImageSize.y * 3);
                const Frame *panels[] = {&mesh[frame], &chunk[frame], &jolt[frame]};
                for (std::size_t panel = 0; panel < 3; ++panel)
                {
                    ASSERT_EQ(panels[panel]->pixels.size(), row * ImageSize.y);
                    for (std::size_t y = 0; y < ImageSize.y; ++y)
                        std::copy_n(panels[panel]->pixels.data() + y * row, row, out.pixels.data() + (y * 3 + panel) * row);
                }
                combined.push_back(std::move(out));
            }
            const auto category = std::filesystem::path("rendering/jolt-comparison");
            const auto name = std::string(motion.name);
            sparkle_test::saveAnimationGif(mesh, sparkle_test::freshResultFilePath(category, name + "_sparkle_mesh.gif"), 50);
            sparkle_test::saveAnimationGif(chunk, sparkle_test::freshResultFilePath(category, name + "_sparkle_chunk.gif"), 50);
            sparkle_test::saveAnimationGif(jolt, sparkle_test::freshResultFilePath(category, name + "_jolt.gif"), 50);
            sparkle_test::saveAnimationGif(combined, sparkle_test::freshResultFilePath(category, name + "_comparison.gif"), 50);
        }
    }

	TEST(JoltComparisonGoldenTest, VoxelMeshSurfaceAnimations)
	{
		using namespace sparkle_test::voxel_mesh_comparison;
		using Frame = sparkle_test::FramebufferImage;
		const auto category = std::filesystem::path("rendering/jolt-comparison/voxel-mesh");
		for (const bool octahedron : {false, true})
		{
			for (const auto &scenario : scenarios)
			{
				SCOPED_TRACE(scenario.name);
				const auto terrain = tunnel(scenario.blocked);
				const auto moving = probe(octahedron);
				const auto name = std::string(scenario.name) + (octahedron ? "_octahedron" : "_box");
				const bool showRoof = std::string(scenario.name) == "tunnel_ceiling";
				const bool reverse = std::string(scenario.name) == "tunnel_reverse";
				std::vector<Frame> sparkle, jolt;
				{
					Scene scene;
					sparkle = scene.meshCastFrames(terrain, moving, scenario.start, scenario.motion, scenario.expected, false, true, showRoof, reverse);
				}
				{
					Scene scene;
					jolt = scene.meshCastFrames(terrain, moving, scenario.start, scenario.motion, scenario.expected, true, true, showRoof, reverse);
				}
				ASSERT_EQ(sparkle.size(), jolt.size());
				std::vector<Frame> combined;
				for (std::size_t i = 0; i < sparkle.size(); ++i)
				{
					Frame out;
					out.size = {ImageSize.x * 2u, ImageSize.y};
					const auto row = static_cast<std::size_t>(ImageSize.x) * 4;
					out.pixels.resize(row * ImageSize.y * 2);
					for (std::size_t y = 0; y < ImageSize.y; ++y)
					{
						std::copy_n(sparkle[i].pixels.data() + y * row, row, out.pixels.data() + y * row * 2);
						std::copy_n(jolt[i].pixels.data() + y * row, row, out.pixels.data() + (y * 2 + 1) * row);
					}
					combined.push_back(std::move(out));
				}
				sparkle_test::saveAnimationGif(sparkle, sparkle_test::freshResultFilePath(category, name + "_sparkle.gif"), 50);
				sparkle_test::saveAnimationGif(jolt, sparkle_test::freshResultFilePath(category, name + "_jolt.gif"), 50);
				sparkle_test::saveAnimationGif(combined, sparkle_test::freshResultFilePath(category, name + "_comparison.gif"), 50);
			}
		}
	}

	TEST(JoltComparisonGoldenTest, NativeConcaveMeshAnimations)
	{
		using namespace sparkle_test::voxel_mesh_comparison;
		using Frame = sparkle_test::FramebufferImage;
		const auto category = std::filesystem::path("rendering/jolt-comparison/voxel-mesh");
		for (const bool hit : {false, true})
		{
			const auto terrain = posts();
			const auto moving = fork();
			const Vector3 motion{hit ? 4.f : 2.5f, 0, 0};
			const std::optional<double> expected = hit ? std::optional<double>(0.75) : std::nullopt;
			std::vector<Frame> sparkle, jolt;
			{
				Scene scene;
				sparkle = scene.meshCastFrames(terrain, moving, {-4, 0, 0}, motion, expected, false, false, false, false);
			}
			{
				Scene scene;
				jolt = scene.meshCastFrames(terrain, moving, {-4, 0, 0}, motion, expected, true, false, false, false, true);
			}
			ASSERT_EQ(sparkle.size(), jolt.size());
			std::vector<Frame> combined;
			for (std::size_t i = 0; i < sparkle.size(); ++i)
			{
				Frame out;
				out.size = {ImageSize.x * 2u, ImageSize.y};
				const auto row = static_cast<std::size_t>(ImageSize.x) * 4;
				out.pixels.resize(row * ImageSize.y * 2);
				for (std::size_t y = 0; y < ImageSize.y; ++y)
				{
					std::copy_n(sparkle[i].pixels.data() + y * row, row, out.pixels.data() + y * row * 2);
					std::copy_n(jolt[i].pixels.data() + y * row, row, out.pixels.data() + (y * 2 + 1) * row);
				}
				combined.push_back(std::move(out));
			}
			const std::string name = hit ? "fork_bridge_hit" : "fork_cavity_clear";
			sparkle_test::saveAnimationGif(sparkle, sparkle_test::freshResultFilePath(category, name + "_sparkle.gif"), 50);
			sparkle_test::saveAnimationGif(jolt, sparkle_test::freshResultFilePath(category, name + "_jolt_compound.gif"), 50);
			sparkle_test::saveAnimationGif(combined, sparkle_test::freshResultFilePath(category, name + "_comparison.gif"), 50);
		}
	}
#endif
}
