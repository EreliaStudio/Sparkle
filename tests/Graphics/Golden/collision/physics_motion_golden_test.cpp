#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "../../../Common/collision/capsule_terrain_fixture.hpp"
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

		sparkle_test::FramebufferImage capture()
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
				renderer->setColor(!physical ? Gray : (penetration ? Red : (contact ? Green : (bounds ? Orange : Blue))));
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
		void voxelTerrain(sparkle_test::capsule_terrain::Layout layout)
		{
			sparkle_test::capsule_terrain::Terrain terrain;
			terrain.add({0, 0, 0}, layout);
			const auto geometry = terrain.bake({0, 0, 0});
			Mesh3D::Builder visual;
			for (const auto &vertex : geometry.opaqueMesh().vertices())
			{
				(void)visual.addVertex({vertex.position, vertex.normal});
			}
			visual.addIndices(geometry.opaqueMesh().indices());
			auto &body = add({-4, -1, -4}, std::move(visual).build());
			body.addComponent<TCollider>().bind(geometry.depthMesh());
			const Vector3 eye{-9, 8, 12};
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
}
