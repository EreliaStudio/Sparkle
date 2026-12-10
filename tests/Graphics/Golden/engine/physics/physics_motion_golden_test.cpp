#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <iomanip>
#include <memory>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "../../../../Common/engine/collision/capsule_terrain_fixture.hpp"
#include "../collision/mesh_preview.hpp"
#include "core/context/update_context.hpp"
#include "engine/collision/chunk_collider.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/light/directional.hpp"
#include "engine/physics/constants.hpp"
#include "engine/physics/physics_component3d.hpp"
#include "engine/physics/physics_system3d.hpp"
#include "engine/rendering/camera_component3d.hpp"
#include "engine/rendering/collider_renderer.hpp"
#include "engine/rendering/color_mesh_3d_renderer.hpp"
#include "engine/rendering/command/draw_engine_view_command.hpp"
#include "engine/rendering/command/viewport_uniform_render_command.hpp"
#include "engine/rendering/engine.hpp"
#include "geometry/primitive3d/mesh.hpp"
#include "geometry/primitive_mesh.hpp"
#include "sparkle_test/gif_comparison.hpp"
#include "sparkle_test/open_gl_test_context.hpp"
#include "sparkle_test/paths.hpp"
#include "ui/widget/text_label.hpp"

namespace
{
	using namespace spk;
	constexpr Vector2UInt ImageSize{320, 240};
	constexpr Vector2UInt PlayerImageSize{480, 270};
	constexpr auto PlayerTick = std::chrono::milliseconds(20);
	constexpr int PlayerTicksPerFrame = 2;
	constexpr int PlayerFrameCount = 101;
	constexpr int PlayerWarmupTicks = 10;
	constexpr float PlayerRadius = 0.35f;
	constexpr float PlayerHalfSegment = 0.45f;
	constexpr float PlayerHalfHeight = PlayerRadius + PlayerHalfSegment;
	constexpr float PlayerStepHeight = 0.35f;
	constexpr RGB Gray{0.48f, 0.48f, 0.48f};
	constexpr RGB Blue{0.05f, 0.4f, 1};
	constexpr RGB Green{0.12f, 0.84f, 0.24f};
	constexpr RGB Red{0.95f, 0.15f, 0.12f};

	struct PlayerTrace
	{
		Vector3 first{};
		Vector3 last{};
		float highest = 0;
		float lowest = 0;
		float farthestX = 0;
		std::size_t groundedTicks = 0;
		std::size_t airborneTicks = 0;
		std::size_t penetrationSamples = 0;
	};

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

		sparkle_test::FramebufferImage capture(bool maskDemo = false, bool traversal = false, Vector2UInt imageSize = ImageSize, const std::function<void(RenderContext &)> &overlay = {})
		{
			// Use committed collision state, never a visual-only oracle.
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
				bool contact = false;
				bool penetration = false;
				for (const auto *collider : body->getComponents<Collider>())
				{
					contact = contact || collider->contactCount() != 0;
					penetration = penetration || (traversal && collider->penetrationCount() != 0);
				}
				if (maskDemo)
				{
					const auto *motion = body->getComponent<PhysicsComponent3D>();
					const auto *collider = body->getComponent<MeshCollider>();
					const bool inGroup = collider != nullptr && (collider->groupMask() & PhysicsComponent3D::PhysicsMask).any();
					renderer->setColor(motion != nullptr ? (motion->velocity() == Vector3{} ? Green : Blue) : (inGroup ? Gray : RGB{0.65f, 0.45f, 0.15f}));
				}
				else
				{
					renderer->setColor(!physical ? Gray : (penetration ? Red : (contact ? Green : Blue)));
				}
			}
			auto &gl = sparkle_test::OpenGLTestContext::instance();
			gl.reset(imageSize);
			_engine.refreshRenderSnapshot();
			const auto snapshot = _engine.latestRenderSnapshot();
			if (!snapshot)
			{
				throw std::runtime_error("Missing physics render snapshot");
			}
			snapshot->execute(gl.renderContext());
			ViewportUniformRenderCommand({.anchor = {0, 0}, .size = imageSize}).execute(gl.renderContext());
			DrawEngineViewCommand(_view->output(), {.anchor = {0, 0}, .size = imageSize}).execute(gl.renderContext());
			if (overlay)
			{
				overlay(gl.renderContext());
			}
			gl.requireNoErrors();
			return gl.capture();
		}

		static void savePlayerGolden(const std::string &name, const std::vector<sparkle_test::FramebufferImage> &frames)
		{
			const auto category = std::filesystem::path("rendering/character-movement");
			const auto expected = sparkle_test::expectedImagesDirectory() / category / (name + "_expected.gif");
			const auto actual = sparkle_test::freshResultFilePath(category, name + "_actual.gif");
			const auto diagnostics = sparkle_test::resultsDirectory() / category / (name + "_frames");
			sparkle_test::GifComparisonOptions options;
			options.image.rgbTolerance = 24;
			options.image.alphaTolerance = 8;
			options.maximumDifferentPixelsPerFrame = 250;
			options.frameDelayMs = static_cast<int>(PlayerTick.count()) * PlayerTicksPerFrame;
			if (!std::filesystem::exists(expected))
			{
				sparkle_test::saveAnimationGif(frames, actual, options.frameDelayMs);
				ADD_FAILURE() << "Missing approved character golden: " << expected << "; actual: " << actual;
			}
			else
			{
				const auto result = sparkle_test::compareAnimationGif(frames, expected, actual, diagnostics, options);
				EXPECT_EQ(result.expectedFrames, result.actualFrames);
				EXPECT_TRUE(result.matches) << actual;
			}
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

		Entity3D &box(Vector3 position, Vector3 size, Collider::GroupMask groups = PhysicsComponent3D::PhysicsMask)
		{
			const auto mesh = Geometry::Primitives::box({}, size);
			auto &body = add(position, sparkle_test::collision::previewMesh(mesh));
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(mesh);
			collider.setGroupMask(groups);
			return body;
		}

		Entity3D &visualBox(Vector3 position, Vector3 size)
		{
			return add(position, sparkle_test::collision::previewMesh(Geometry::Primitives::box({}, size)));
		}

		Entity3D &sphere(Vector3 position, float radius)
		{
			const auto mesh = Geometry::Primitives::sphere({}, radius);
			auto &body = add(position, sparkle_test::collision::previewMesh(mesh));
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(mesh);
			collider.setGroupMask(PhysicsComponent3D::PhysicsMask);
			return body;
		}

		Entity3D &capsule(Vector3 position, float radius, float halfSegmentLength)
		{
			const auto mesh = Geometry::Primitives::capsule({}, radius, halfSegmentLength);
			auto &body = add(position, sparkle_test::collision::previewMesh(mesh));
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(mesh);
			collider.setGroupMask(PhysicsComponent3D::PhysicsMask);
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
				auto &collider = body.addComponent<TCollider>();
				collider.bind(geometry.depthMesh());
				collider.setGroupMask(PhysicsComponent3D::PhysicsMask);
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

		// Both camera captures use the same committed pose and the same physics tick.
		// The first-person capture hides only the renderer, never the collider.
		PlayerTrace recordPlayerViews(
			const std::string &name,
			Entity3D &player,
			Vector3 facing,
			const std::function<void(int)> &control)
		{
			facing.y = 0;
			facing = facing.normalized();
			const Vector3 right{-facing.z, 0, facing.x};
			auto &physics = *player.getComponent<PhysicsComponent3D>();
			auto &renderer = *player.getComponent<ColorMesh3DRenderer>();
			_view->setResolution(PlayerImageSize);
			_camera.getComponent<CameraComponent3D>()->setPerspective(1.05f, static_cast<float>(PlayerImageSize.x) / PlayerImageSize.y, 0.05f, 60);

			TextLabel title("View");
			TextLabel state("State");
			TextLabel telemetry("Telemetry");
			const auto configureLabel = [](TextLabel &label, int y) {
				label.setGeometry({.anchor = {6, y}, .size = {468, 23}});
				label.setAlignment({Alignment::Horizontal::Left, Alignment::Vertical::Center});
				label.setTextSize({14, 1});
				label.activate();
			};
			configureLabel(title, 4);
			configureLabel(state, 26);
			configureLabel(telemetry, 242);
			const auto overlay = [&](RenderContext &context) {
				RenderSnapshot::Builder builder;
				title.buildRenderSnapshot(builder);
				state.buildRenderSnapshot(builder);
				telemetry.buildRenderSnapshot(builder);
				builder.build().execute(context);
			};
			std::vector<sparkle_test::FramebufferImage> firstPerson;
			std::vector<sparkle_test::FramebufferImage> thirdPerson;
			firstPerson.reserve(PlayerFrameCount);
			thirdPerson.reserve(PlayerFrameCount);
			PlayerTrace trace;
			trace.first = player.transform().position();
			trace.highest = trace.lowest = trace.first.y;
			trace.farthestX = trace.first.x;
			int tick = 0;
			for (int frame = 0; frame < PlayerFrameCount; ++frame)
			{
				if (frame != 0)
				{
					for (int substep = 0; substep < PlayerTicksPerFrame; ++substep)
					{
						control(tick);
						++tick;
						UpdateContext context{PlayerTick * tick, PlayerTick};
						_engine.updateState(context);
						const auto position = player.transform().position();
						trace.highest = (std::max)(trace.highest, position.y);
						trace.lowest = (std::min)(trace.lowest, position.y);
						trace.farthestX = (std::max)(trace.farthestX, position.x);
						if (physics.isGrounded())
						{
							++trace.groundedTicks;
						}
						else
						{
							++trace.airborneTicks;
						}
						for (const auto *collider : player.getComponents<Collider>())
						{
							trace.penetrationSamples += collider->penetrationCount() != 0 ? 1 : 0;
						}
					}
				}
				const auto position = player.transform().position();
				const auto velocity = physics.velocity();
				const auto normal = physics.grounded().normal();
				const bool grounded = physics.isGrounded();
				bool penetrating = false;
				for (const auto *collider : player.getComponents<Collider>())
				{
					penetrating = penetrating || collider->penetrationCount() != 0;
				}
				state.setText(penetrating ? "PENETRATION" : (grounded ? "GROUNDED" : "AIRBORNE"));
				state.setGlyphColor(penetrating ? Color{Red.r, Red.g, Red.b, 1} : (grounded ? Color{Green.r, Green.g, Green.b, 1} : Color{Blue.r, Blue.g, Blue.b, 1}));
				std::ostringstream info;
				info << std::fixed << std::setprecision(2) << "Y " << position.y << " | V " << velocity.x << ", " << velocity.y << ", " << velocity.z << " | N.y " << normal.y;
				telemetry.setText(info.str());

				const auto eye = position + Vector3{0, 0.60f, 0};
				const auto firstTarget = eye + facing - Vector3{0, 0.16f, 0};
				_camera.transform().place(eye);
				_camera.transform().setRotation(Quaternion::lookAt(eye, firstTarget));
				title.setText(name + " | FIRST PERSON");
				renderer.deactivate();
				firstPerson.push_back(capture(false, true, PlayerImageSize, overlay));
				renderer.activate();

				const auto thirdEye = position - facing * Vector3{3.4f, 3.4f, 3.4f} + right * Vector3{0.65f, 0.65f, 0.65f} + Vector3{0, 1.8f, 0};
				const auto thirdTarget = position + facing * Vector3{1.15f, 1.15f, 1.15f} + Vector3{0, 0.2f, 0};
				_camera.transform().place(thirdEye);
				_camera.transform().setRotation(Quaternion::lookAt(thirdEye, thirdTarget));
				title.setText(name + " | THIRD PERSON");
				thirdPerson.push_back(capture(false, true, PlayerImageSize, overlay));
			}
			trace.last = player.transform().position();
			EXPECT_EQ(trace.penetrationSamples, 0u) << name;
			EXPECT_NE(firstPerson.front().pixels, firstPerson[PlayerFrameCount / 2].pixels);
			EXPECT_NE(thirdPerson.front().pixels, thirdPerson[PlayerFrameCount / 2].pixels);
			savePlayerGolden(name + "_FPS", firstPerson);
			savePlayerGolden(name + "_TPS", thirdPerson);
			sparkle_test::OpenGLTestContext::instance().reset();
			return trace;
		}

		void record(const std::string &name, bool expectChange = true, const std::function<void(int)> &checkFrame = {}, bool maskDemo = false, bool traversal = false)
		{
			std::vector<sparkle_test::FramebufferImage> frames;
			const auto delta = std::chrono::milliseconds(50);
			for (int i = 0; i < 41; ++i)
			{
				if (checkFrame)
				{
					checkFrame(i);
				}
				frames.push_back(capture(maskDemo, traversal));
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
	}

	template <typename TCollider>
	void CapsuleVoxelSlope(const char *name)
	{
		Scene scene;
		scene.voxelTerrain<TCollider>(sparkle_test::capsule_terrain::Layout::Slope);
		auto &capsule = scene.capsule({0.5f, 2.5f, -0.5f}, 0.35f, 0.6f);
		capsule.addComponent<PhysicsComponent3D>().setVelocity({0, -1, 0});
		scene.record(name);
	}

	template <typename TCollider>
	void CapsuleVoxelStair(const char *name)
	{
		Scene scene;
		scene.voxelTerrain<TCollider>(sparkle_test::capsule_terrain::Layout::Stair);
		auto &capsule = scene.capsule({0.5f, 2.5f, -0.5f}, 0.35f, 0.6f);
		capsule.addComponent<PhysicsComponent3D>().setVelocity({0, -1, 0});
		scene.record(name);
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

	TEST(PhysicsMotionGoldenTest, TraversesUnmarkedCubeAndStopsAtPhysicalCube)
	{
		Scene scene;
		auto &moving = scene.box({-4, 0, 0}, {1, 1, 1});
		auto &ignored = scene.box({-1, 0, 0}, {1, 1, 1}, {});
		auto &obstacle = scene.box({3, 0, 0}, {1, 1, 1});
		ASSERT_TRUE(ignored.getComponent<MeshCollider>()->hasGeometry());
		ASSERT_TRUE(ignored.getComponent<MeshCollider>()->groupMask().none());
		auto &physics = moving.addComponent<PhysicsComponent3D>();
		physics.setVelocity({5, 0, 0});
		scene.record(
			"TraversesUnmarkedCubeAndStopsAtPhysicalCube",
			true,
			[&](int frame) {
				EXPECT_NEAR(moving.transform().position().x, (std::min)(-4.0f + 0.25f * frame, 2.0f), 1e-3f);
				EXPECT_NEAR(physics.velocity().x, frame < 24 ? 5.0f : 0.0f, 1e-4f);
				EXPECT_EQ(ignored.transform().position(), Vector3(-1, 0, 0));
				EXPECT_EQ(obstacle.transform().position(), Vector3(3, 0, 0));
			},
			true);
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

	void triggerWallGolden(bool player, const char *name)
	{
		Scene scene;
		scene.voxelCamera({-2, 3, 12});
		auto &actor = scene.box({-4, 0, 0}, {0.65f, 0.65f, 0.65f});
		auto &wall = scene.box({1.5f, 0, 0}, {0.5f, 2.4f, 1.5f});
		auto &sensor = scene.emptyBody({-1.6f, 0, 0});
		auto &collider = sensor.addComponent<MeshCollider>();
		collider.bind(Geometry::Primitives::box({}, {2, 2, 2}));
		collider.setIsTrigger(true);
		auto &wire = sensor.addComponent<ColliderRenderer>();
		auto &trigger = collider;
		const auto playerTag = NamedMaskRegistry::tags().registerName("trigger-golden-player");
		trigger.setContactFilter({.tags = playerTag, .groups = PhysicsComponent3D::PhysicsMask});
		if (player)
		{
			actor.addTag("trigger-golden-player");
		}
		else
		{
			actor.addTag("trigger-golden-npc");
		}
		auto &motion = actor.addComponent<PhysicsComponent3D>();
		motion.setVelocity({4, 0, 0});
		auto &wallMotion = wall.addComponent<PhysicsComponent3D>();
		int entries = 0, exits = 0;
		auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &hit) {
			ASSERT_NE(hit.other.collider, nullptr);
			EXPECT_EQ(hit.other.collider->owner(), &actor);
			++entries;
			wire.setColor(Green);
			wallMotion.setVelocity({0, 6, 0});
		});
		auto exit = trigger.OnExit().subscribe([&](const CollisionHit &hit) {
			ASSERT_NE(hit.other.collider, nullptr);
			EXPECT_EQ(hit.other.collider->owner(), &actor);
			++exits;
			wire.setColor({0.1f, 0.8f, 1});
		});
		scene.record(name, true, [&](int frame) {
			if (wall.transform().position().y >= 2.9f)
			{
				wallMotion.setVelocity({});
			}
			if (frame == 20)
			{
				EXPECT_EQ(entries, player ? 1 : 0);
				EXPECT_GT(actor.transform().position().x, -1.5f);
			}
			if (frame == 40)
			{
				EXPECT_EQ(entries, player ? 1 : 0);
				EXPECT_EQ(exits, player ? 1 : 0);
				EXPECT_NEAR(actor.transform().position().x, player ? 4.0f : 0.925f, 1e-3);
				EXPECT_EQ(motion.velocity(), player ? Vector3(4, 0, 0) : Vector3{});
				EXPECT_GE(wall.transform().position().y, player ? 2.9f : 0.0f);
				if (!player)
				{
					EXPECT_EQ(wall.transform().position().y, 0);
				}
			}
		});
	}

	TEST(PhysicsMotionGoldenTest, TraversalFallAndLand)
	{
		Scene scene;
		scene.box({0, -2, 0}, {10, 0.5f, 3});
		auto &body = scene.capsule({0, 2, 0}, 0.35f, 0.45f);
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		scene.record("TraversalFallAndLand", true, {}, false, true);
		EXPECT_TRUE(physics.isGrounded());
		EXPECT_NEAR(body.transform().position().y, -0.95f, 1e-3f);
	}

	TEST(PhysicsMotionGoldenTest, TraversalJump)
	{
		Scene scene;
		scene.box({0, -2, 0}, {10, 0.5f, 3});
		auto &body = scene.capsule({0, -0.95f, 0}, 0.35f, 0.45f);
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		scene.record(
			"TraversalJump",
			true,
			[&](int frame) {
				if (frame == 2)
				{
					EXPECT_TRUE(physics.isGrounded());
					physics.addVelocity({0, 5, 0});
				}
			},
			false,
			true);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, TraversalLedge)
	{
		Scene scene;
		scene.box({-2.5f, -2, 0}, {5, 0.5f, 3});
		scene.box({2.5f, -4, 0}, {5, 0.5f, 3});
		auto &body = scene.capsule({-3, -0.95f, 0}, 0.35f, 0.45f);
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(0.35f);
		physics.setVelocity({2.5f, 0, 0});
		scene.record("TraversalLedge", true, {}, false, true);
		EXPECT_LT(body.transform().position().y, -1.5f);
	}

	void traversalStairGolden(float height, bool ceiling, const char *name)
	{
		Scene scene;
		scene.box({0, -2, 0}, {12, 0.5f, 3});
		scene.box({0, -1.75f + height / 2, 0}, {2, height, 2});
		if (ceiling)
		{
			// The standing body reaches y=-0.75. Leave 0.25 units
			// of headroom, less than the 0.30-unit step.
			scene.box({0, -0.425f, 0}, {5, 0.15f, 2});
		}
		auto &body = scene.box({-3, -1.25f, 0}, {0.5f, 1, 0.5f});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(0.4f);
		physics.setVelocity({3, 0, 0});
		scene.record(name, true, {}, false, true);
		EXPECT_TRUE(physics.isGrounded());
		if (height > physics.stepHeight() || ceiling)
		{
			EXPECT_LT(body.transform().position().x, -1);
		}
		else
		{
			EXPECT_GT(body.transform().position().x, 1);
		}
	}

	TEST(PhysicsMotionGoldenTest, TraversalStepUpDown)
	{
		traversalStairGolden(0.3f, false, "TraversalStepUpDown");
	}

	TEST(PhysicsMotionGoldenTest, TraversalHighStep)
	{
		traversalStairGolden(0.65f, false, "TraversalHighStep");
	}

	TEST(PhysicsMotionGoldenTest, TraversalLowCeiling)
	{
		traversalStairGolden(0.3f, true, "TraversalLowCeiling");
	}

	TEST(PhysicsMotionGoldenTest, TraversalWalkableSlope)
	{
		Scene scene;
		// Elevated three-quarter view exposes the ramp's upper surface and depth.
		scene.voxelCamera({-8, 6, 12});
		auto &ramp = scene.box({0, -1, 0}, {6, 0.25f, 3});
		ramp.transform().rotate({0, 0, 45});
		auto &body = scene.box({-1.6f, -0.5f, 0}, {0.5f, 1, 0.5f});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(0.35f);
		scene.record(
			"TraversalWalkableSlope",
			true,
			[&](int frame) {
				if (frame == 15)
				{
					physics.setVelocity({2, 0, 0});
				}
			},
			false,
			true);
		EXPECT_GT(body.transform().position().x, -1.6f);
	}

	TEST(PhysicsMotionGoldenTest, TraversalJumpBelowCeiling)
	{
		Scene scene;
		scene.box({0, -2, 0}, {8, 0.5f, 3});
		scene.box({0, 0.65f, 0}, {4, 0.2f, 3});
		auto &body = scene.box({0, -1.25f, 0}, {0.5f, 1, 0.5f});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		scene.record(
			"TraversalJumpBelowCeiling",
			true,
			[&](int frame) {
				if (frame == 2)
				{
					physics.addVelocity({0, 7, 0});
				}
				EXPECT_LE(body.transform().position().y, 0.051f);
			},
			false,
			true);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, TraversalSteepSlope)
	{
		Scene scene;
		auto &ramp = scene.box({0, -0.5f, 0}, {6, 0.25f, 3});
		ramp.transform().rotate({0, 0, 60});
		auto &body = scene.box({0, 2, 0}, {0.5f, 1, 0.5f});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		scene.record("TraversalSteepSlope", true, {}, false, true);
		EXPECT_FALSE(physics.isGrounded());
		EXPECT_LT(body.transform().position().x, 0);
	}

	TEST(PhysicsMotionGoldenTest, TraversalSupportDestroyed)
	{
		Scene scene;
		auto &support = scene.box({0, -1, 0}, {5, 0.4f, 3});
		scene.box({0, -3.4f, 0}, {10, 0.5f, 3});
		auto &body = scene.box({0, -0.3f, 0}, {0.5f, 1, 0.5f});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		scene.record(
			"TraversalSupportDestroyed",
			true,
			[&](int frame) {
				if (frame == 5)
				{
					EXPECT_TRUE(physics.isGrounded());
					support.getComponent<MeshCollider>()->unbind();
					support.getComponent<ColorMesh3DRenderer>()->deactivate();
				}
			},
			false,
			true);
		EXPECT_TRUE(physics.isGrounded());
		EXPECT_NEAR(body.transform().position().y, -2.65f, 1e-3);
	}

	TEST(PhysicsMotionGoldenTest, TraversalClimbUsingExistingTrigger)
	{
		Scene scene;
		scene.box({0, -2, 0}, {10, 0.5f, 3});
		for (int i = 0; i < 7; ++i)
		{
			scene.box({0, -1.3f + 0.5f * i, -0.75f}, {1, 0.08f, 0.08f}, {});
		}
		auto &sensor = scene.emptyBody({0, 0, 0});
		auto &zone = sensor.addComponent<MeshCollider>();
		zone.bind(Geometry::Primitives::box({}, {1.4f, 3.5f, 1.2f}));
		zone.setIsTrigger(true);
		sensor.addComponent<ColliderRenderer>();
		auto &body = scene.box({-1.6f, -1.25f, 0}, {0.5f, 1, 0.5f});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setVelocity({2, 0, 0});
		bool climbing = false;
		auto entered = zone.OnEntry().subscribe([&](const CollisionHit &hit) {
			if (hit.other.collider != nullptr && hit.other.collider->owner() == &body)
			{
				climbing = true;
				physics.setGravityEnabled(false);
				physics.setVelocity({0, 2, 0});
			}
		});
		scene.record(
			"TraversalClimbUsingExistingTrigger",
			true,
			[&](int frame) {
				if (frame == 27 && climbing)
				{
					physics.setGravityEnabled(true);
					physics.setVelocity({-3, 2, 0});
				}
			},
			false,
			true);
		EXPECT_TRUE(climbing);
		EXPECT_TRUE(physics.isGravityEnabled());
	}

	TEST(PhysicsMotionGoldenTest, TraversalMultipleBodies)
	{
		Scene scene;
		scene.box({0, -2, 0}, {12, 0.5f, 5});
		for (int i = 0; i < 4; ++i)
		{
			auto &body = scene.box({-4.0f + i * 2.0f, 1.0f + 0.3f * i, 0}, {0.5f, 1, 0.5f});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
		}
		scene.record("TraversalMultipleBodies", true, {}, false, true);
	}

	// Deterministic game-side input. The tests never move the player transform
	// after spawning: only PhysicsSystem3D resolves the requested velocities.
	void drivePlayer(PhysicsComponent3D &physics, Vector3 direction, bool jump = false)
	{
		direction.y = physics.isGrounded() ? 0 : physics.velocity().y;
		if (jump && physics.isGrounded())
		{
			direction.y = 5.0f;
		}
		physics.setVelocity(direction);
	}

	Entity3D &makePlayer(Scene &scene, Vector3 position)
	{
		auto &player = scene.capsule(position, PlayerRadius, PlayerHalfSegment);
		auto &physics = player.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setMaxSlopeAngle(50);
		physics.setStepHeight(PlayerStepHeight);
		return player;
	}

	void playerFloor(Scene &scene)
	{
		scene.box({0, -0.25f, 0}, {24, 0.5f, 16});
		// Non-colliding distance markers make camera motion legible on a flat mesh.
		for (int i = -10; i <= 10; ++i)
		{
			const float x = static_cast<float>(i);
			scene.visualBox({x, 0.015f, -2.4f}, {0.07f, 0.03f, 0.5f});
			scene.visualBox({x, 0.015f, 2.4f}, {0.07f, 0.03f, 0.5f});
			if (i % 3 == 0)
			{
				scene.visualBox({x, 0.25f, -3.2f}, {0.12f, 0.5f, 0.12f});
			}
		}
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsWalkStopAndStrafe)
	{
		Scene scene;
		playerFloor(scene);
		auto &player = makePlayer(scene, {-5, PlayerHalfHeight, 0});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("WalkStopAndStrafe", player, {1, 0, 0}, [&](int tick) {
			Vector3 desired{};
			if (tick >= PlayerWarmupTicks && tick < 90)
			{
				desired = {3, 0, 0};
			}
			else if (tick >= 110 && tick < 160)
			{
				desired = {0, 0, 2};
			}
			drivePlayer(physics, desired);
		});
		EXPECT_NEAR(trace.last.x, -0.2f, 1e-3);
		EXPECT_NEAR(trace.last.z, 2, 1e-3);
		EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 1e-3);
		EXPECT_EQ(physics.velocity(), Vector3{});
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsDiagonalWalk)
	{
		Scene scene;
		playerFloor(scene);
		auto &player = makePlayer(scene, {-5, PlayerHalfHeight, -4});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("DiagonalWalk", player, {1, 0, 1}, [&](int tick) {
			drivePlayer(physics, tick >= PlayerWarmupTicks && tick < 150 ? Vector3{2, 0, 2} : Vector3{});
		});
		EXPECT_NEAR(trace.last.x, 0.6f, 1e-3);
		EXPECT_NEAR(trace.last.z, 1.6f, 1e-3);
		EXPECT_TRUE(physics.isGrounded());
	}

	void playerJumpGolden(const char *name, bool moving, bool ceiling)
	{
		Scene scene;
		playerFloor(scene);
		if (ceiling)
		{
			scene.box({-1, 2.15f, 0}, {5, 0.3f, 5});
		}
		auto &player = makePlayer(scene, {-1, PlayerHalfHeight, 0});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews(name, player, {1, 0, 0}, [&](int tick) {
			drivePlayer(physics, moving && tick >= PlayerWarmupTicks && tick < 140 ? Vector3{2, 0, 0} : Vector3{}, tick == 30);
		});
		EXPECT_GT(trace.airborneTicks, 0u);
		EXPECT_GT(trace.highest, PlayerHalfHeight + 0.15f);
		if (ceiling)
		{
			EXPECT_LE(trace.highest, 2.0f - PlayerHalfHeight + 1e-3f);
		}
		else
		{
			EXPECT_GT(trace.highest, PlayerHalfHeight + 1);
		}
		EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 1e-3);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsStandingJump)
	{
		playerJumpGolden("StandingJump", false, false);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsMovingJump)
	{
		playerJumpGolden("MovingJump", true, false);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsJumpUnderCeiling)
	{
		playerJumpGolden("JumpUnderCeiling", false, true);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsFallFromLedge)
	{
		Scene scene;
		scene.box({-5, -0.25f, 0}, {10, 0.5f, 8});
		scene.box({5, -2.25f, 0}, {10, 0.5f, 8});
		auto &player = makePlayer(scene, {-3, PlayerHalfHeight, 0});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("FallFromLedge", player, {1, 0, 0}, [&](int tick) {
			drivePlayer(physics, tick >= PlayerWarmupTicks && tick < 170 ? Vector3{2.5f, 0, 0} : Vector3{});
		});
		EXPECT_GT(trace.last.x, 2);
		EXPECT_GT(trace.airborneTicks, 0u);
		EXPECT_NEAR(trace.last.y, PlayerHalfHeight - 2, 1e-3);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsFreeFall)
	{
		Scene scene;
		playerFloor(scene);
		auto &player = makePlayer(scene, {0, 5, 0});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("FreeFall", player, {1, 0, 0}, [&](int) {
			// No movement command during this gravity-only scenario.
		});
		EXPECT_GT(trace.airborneTicks, 0u);
		EXPECT_GT(trace.groundedTicks, 0u);
		EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 1e-3);
		EXPECT_TRUE(physics.isGrounded());
	}

	float playerRamp(Scene &scene, float angle, float run = 4, bool visualStairs = false)
	{
		constexpr float thickness = 0.2f;
		const float radians = angle * std::numbers::pi_v<float> / 180;
		const float height = run * std::tan(radians);
		const float length = run / std::cos(radians);
		auto &ramp = scene.box({run / 2 + thickness / 2 * std::sin(radians), height / 2 - thickness / 2 * std::cos(radians), 0}, {length, thickness, 6});
		ramp.transform().rotate({0, 0, angle});
		if (visualStairs)
		{
			ramp.getComponent<ColorMesh3DRenderer>()->deactivate();
			constexpr int steps = 8;
			for (int i = 0; i < steps; ++i)
			{
				const float top = height * (i + 1) / steps;
				scene.visualBox({run * (i + 0.5f) / steps, top / 2, 0}, {run / steps, top, 6});
			}
		}
		scene.box({run + 3, height / 2, 0}, {6, height, 6});
		return height;
	}

	void playerRampGolden(const char *name, float angle, bool descending = false, bool diagonal = false, bool visualStairs = false)
	{
		Scene scene;
		playerFloor(scene);
		const float height = playerRamp(scene, angle, 4, visualStairs);
		const Vector3 start = descending ? Vector3{5.5f, height + PlayerHalfHeight, 0} : Vector3{-1.5f, PlayerHalfHeight, diagonal ? -2.0f : 0.0f};
		auto &player = makePlayer(scene, start);
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		if (angle > physics.maxSlopeAngle())
		{
			physics.setStepHeight(0);
		}
		const Vector3 direction{descending ? -2.8f : 2.8f, 0, diagonal ? 0.65f : 0.0f};
		const auto trace = scene.recordPlayerViews(name, player, direction, [&](int tick) {
			drivePlayer(physics, tick >= PlayerWarmupTicks && tick < 180 ? direction : Vector3{});
		});
		if (angle > physics.maxSlopeAngle())
		{
			EXPECT_LT(trace.farthestX, 1.0f);
			EXPECT_LT(trace.highest, PlayerHalfHeight + 0.6f);
		}
		else if (descending)
		{
			EXPECT_LT(trace.last.x, -0.5f);
			EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 2e-3);
			EXPECT_TRUE(physics.isGrounded());
		}
		else
		{
			EXPECT_GT(trace.last.x, 4.5f);
			EXPECT_NEAR(trace.last.y, height + PlayerHalfHeight, 2e-3);
			EXPECT_TRUE(physics.isGrounded());
		}
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsRamp15)
	{
		playerRampGolden("Ramp15Up", 15);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsRamp30)
	{
		playerRampGolden("Ramp30Up", 30);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsRamp45)
	{
		playerRampGolden("Ramp45Up", 45);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsRamp50)
	{
		playerRampGolden("Ramp50LimitUp", 50);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsRamp60Rejected)
	{
		playerRampGolden("Ramp60Rejected", 60);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsRamp45Down)
	{
		playerRampGolden("Ramp45Down", 45, true);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsDiagonalRamp45)
	{
		playerRampGolden("Ramp45Diagonal", 45, false, true);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsLateralSlope)
	{
		Scene scene;
		playerFloor(scene);
		playerRamp(scene, 45);
		auto &player = makePlayer(scene, {2, 3.2f, -1.8f});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("Ramp45Lateral", player, {0, 0, 1}, [&](int tick) {
			drivePlayer(physics, tick >= 35 && tick < 160 ? Vector3{0, 0, 1.4f} : Vector3{});
		});
		EXPECT_NEAR(trace.last.x, 2, 1e-3);
		EXPECT_GT(trace.last.z, 1);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsStairsWithRampColliderUp)
	{
		playerRampGolden("VisualStairsRampColliderUp", 30, false, false, true);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsStairsWithRampColliderDown)
	{
		playerRampGolden("VisualStairsRampColliderDown", 30, true, false, true);
	}

	void playerStairsGolden(const char *name, bool descending, bool diagonal)
	{
		Scene scene;
		playerFloor(scene);
		constexpr float rise = 0.25f;
		constexpr float run = 0.8f;
		constexpr int steps = 5;
		for (int i = 0; i < steps; ++i)
		{
			const float top = rise * (i + 1);
			scene.box({run * (i + 0.5f), top / 2, 0}, {run, top, 5});
		}
		scene.box({steps * run + 3, steps * rise / 2, 0}, {6, steps * rise, 5});
		const Vector3 start = descending ? Vector3{5.5f, steps * rise + PlayerHalfHeight, 0} : Vector3{-1.5f, PlayerHalfHeight, diagonal ? -1.5f : 0.0f};
		auto &player = makePlayer(scene, start);
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const Vector3 direction{descending ? -2.8f : 2.8f, 0, diagonal ? 0.65f : 0.0f};
		const auto trace = scene.recordPlayerViews(name, player, direction, [&](int tick) {
			drivePlayer(physics, tick >= PlayerWarmupTicks && tick < 165 ? direction : Vector3{});
		});
		EXPECT_TRUE(physics.isGrounded());
		if (descending)
		{
			EXPECT_LT(trace.last.x, -0.5f);
			EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 2e-3);
		}
		else
		{
			EXPECT_GT(trace.last.x, 4.5f);
			EXPECT_NEAR(trace.last.y, steps * rise + PlayerHalfHeight, 2e-3);
		}
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsPhysicalStairsUp)
	{
		playerStairsGolden("PhysicalStairsUp", false, false);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsPhysicalStairsDown)
	{
		playerStairsGolden("PhysicalStairsDown", true, false);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsPhysicalStairsDiagonal)
	{
		playerStairsGolden("PhysicalStairsDiagonal", false, true);
	}

	void playerStepGolden(const char *name, float height, bool ceiling)
	{
		Scene scene;
		playerFloor(scene);
		scene.box({1, height / 2, 0}, {2, height, 5});
		if (ceiling)
		{
			scene.box({-0.8f, 1.9f, 0}, {3, 0.2f, 5});
		}
		auto &player = makePlayer(scene, {-2.5f, PlayerHalfHeight, 0});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews(name, player, {1, 0, 0}, [&](int tick) {
			drivePlayer(physics, tick >= PlayerWarmupTicks && tick < 170 ? Vector3{2.5f, 0, 0} : Vector3{});
		});
		EXPECT_TRUE(physics.isGrounded());
		if (height > PlayerStepHeight || ceiling)
		{
			EXPECT_LT(trace.last.x, 0.1f);
			EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 2e-3);
		}
		else
		{
			EXPECT_GT(trace.last.x, 2.5f);
			EXPECT_GE(trace.highest, PlayerHalfHeight + height - 2e-3f);
			EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 2e-3);
		}
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsLowStep)
	{
		playerStepGolden("LowStepUpAndDown", 0.25f, false);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsHighStep)
	{
		playerStepGolden("HighStepRejected", 0.8f, false);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsStepUnderCeiling)
	{
		playerStepGolden("StepUnderLowCeiling", 0.30f, true);
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsWallSlide)
	{
		Scene scene;
		playerFloor(scene);
		scene.box({0.25f, 1.5f, 0}, {0.5f, 3, 12});
		auto &player = makePlayer(scene, {-2.5f, PlayerHalfHeight, -3});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("WallSlide", player, {1, 0, 0.5f}, [&](int tick) {
			drivePlayer(physics, tick >= PlayerWarmupTicks && tick < 170 ? Vector3{2, 0, 1.7f} : Vector3{});
		});
		EXPECT_LT(trace.last.x, -0.3f);
		EXPECT_GT(trace.last.z, 1);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsJumpAndWallSlide)
	{
		Scene scene;
		playerFloor(scene);
		scene.box({0.1f, 3, 0}, {0.2f, 6, 12});
		constexpr float startX = -PlayerRadius - 0.5f;
		constexpr float startZ = -2.0f;
		constexpr float lateralSpeed = 1.5f;
		constexpr int launchTick = PlayerWarmupTicks;
		constexpr int stopTick = launchTick + 75;
		auto &player = makePlayer(scene, {startX, PlayerHalfHeight, startZ});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		std::size_t airborneWallSamples = 0;
		const auto trace = scene.recordPlayerViews("JumpAndWallSlide", player, {1, 0, 0.75f}, [&](int tick) {
			if (tick == launchTick)
			{
				EXPECT_TRUE(physics.isGrounded());
				physics.setVelocity({2, 5, lateralSpeed});
			}
			else if (tick > launchTick && tick <= stopTick)
			{
				const auto position = player.transform().position();
				const auto velocity = physics.velocity();
				const double time = (tick - launchTick) * 0.02;
				const double expectedX = (std::min)(-static_cast<double>(PlayerRadius), startX + 2 * time);
				EXPECT_NEAR(position.x, expectedX, 2e-3) << tick;
				EXPECT_NEAR(position.z, startZ + lateralSpeed * time, 2e-3) << tick;
				EXPECT_NEAR(velocity.z, lateralSpeed, 2e-3) << tick;
				if (time > 0.25)
				{
					EXPECT_NEAR(velocity.x, 0, 2e-3) << tick;
					if (position.y > PlayerHalfHeight + 0.1f)
					{
						++airborneWallSamples;
						EXPECT_FALSE(physics.isGrounded()) << tick;
					}
				}
				if (tick == stopTick)
				{
					physics.setVelocity({});
				}
			}
		});
		EXPECT_GT(airborneWallSamples, 0u);
		EXPECT_GT(trace.highest, PlayerHalfHeight + 1);
		EXPECT_NEAR(trace.last.x, -PlayerRadius, 2e-3);
		EXPECT_NEAR(trace.last.z, startZ + lateralSpeed * 1.5f, 2e-3);
		EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 2e-3);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsVoxelChunkSeam)
	{
		Scene scene;
		scene.voxelTerrain<MeshCollider>(sparkle_test::capsule_terrain::Layout::Flat, true);
		auto &player = makePlayer(scene, {-3, PlayerHalfHeight, -0.5f});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("VoxelChunkSeam", player, {1, 0, 0}, [&](int tick) {
			drivePlayer(physics, tick >= PlayerWarmupTicks && tick < 175 ? Vector3{2, 0, 0} : Vector3{});
		});
		EXPECT_GT(trace.last.x, 2);
		EXPECT_NEAR(trace.last.y, PlayerHalfHeight, 2e-3);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsSupportRemoved)
	{
		Scene scene;
		auto &support = scene.box({0, -0.25f, 0}, {5, 0.5f, 5});
		scene.box({0, -2.25f, 0}, {12, 0.5f, 12});
		auto &player = makePlayer(scene, {0, PlayerHalfHeight, 0});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("SupportRemoved", player, {1, 0, 0}, [&](int tick) {
			if (tick == 30)
			{
				EXPECT_TRUE(physics.isGrounded());
				support.getComponent<MeshCollider>()->unbind();
				support.getComponent<ColorMesh3DRenderer>()->deactivate();
			}
		});
		EXPECT_GT(trace.airborneTicks, 0u);
		EXPECT_NEAR(trace.last.y, PlayerHalfHeight - 2, 1e-3);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsClimbAndJumpAway)
	{
		Scene scene;
		playerFloor(scene);
		for (int i = 0; i < 9; ++i)
		{
			scene.visualBox({0.75f, 0.3f + i * 0.4f, 0}, {0.08f, 0.08f, 1.1f});
		}
		scene.visualBox({0.75f, 1.8f, -0.55f}, {0.1f, 3.6f, 0.1f});
		scene.visualBox({0.75f, 1.8f, 0.55f}, {0.1f, 3.6f, 0.1f});
		auto &sensor = scene.emptyBody({0, 1.8f, 0});
		auto &zone = sensor.addComponent<MeshCollider>();
		zone.bind(Geometry::Primitives::box({}, {1.0f, 3.6f, 1.4f}));
		zone.setIsTrigger(true);
		sensor.addComponent<ColliderRenderer>();
		auto &player = makePlayer(scene, {-2, PlayerHalfHeight, 0});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		bool entered = false;
		bool released = false;
		auto entry = zone.OnEntry().subscribe([&](const CollisionHit &hit) {
			if (!released && hit.other.collider != nullptr && hit.other.collider->owner() == &player)
			{
				entered = true;
				physics.setGravityEnabled(false);
			}
		});
		const auto trace = scene.recordPlayerViews("ClimbAndJumpAway", player, {1, 0, 0}, [&](int tick) {
			if (!entered)
			{
				drivePlayer(physics, tick >= PlayerWarmupTicks ? Vector3{2, 0, 0} : Vector3{});
			}
			else if (!released && tick < 105)
			{
				physics.setVelocity({0, 1.8f, 0});
			}
			else if (!released && tick < 130)
			{
				physics.setVelocity({0, -1.4f, 0});
			}
			else if (!released)
			{
				released = true;
				physics.setGravityEnabled(true);
				physics.setVelocity({-2, 3, 0});
			}
		});
		EXPECT_TRUE(entered);
		EXPECT_TRUE(released);
		EXPECT_GT(trace.highest, PlayerHalfHeight + 1);
		EXPECT_TRUE(physics.isGravityEnabled());
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, PlayerViewsCombinedTraversal)
	{
		Scene scene;
		playerFloor(scene);
		scene.box({-2, 0.125f, 0}, {1, 0.25f, 4});
		scene.box({-0.5f, 0.125f, 0}, {1, 0.25f, 4});
		const float height = playerRamp(scene, 30, 2.0f);
		scene.box({5, height + 1.0f, 0}, {0.3f, 2, 5});
		auto &player = makePlayer(scene, {-4, PlayerHalfHeight, 0});
		auto &physics = *player.getComponent<PhysicsComponent3D>();
		const auto trace = scene.recordPlayerViews("CombinedTraversal", player, {1, 0, 0}, [&](int tick) {
			drivePlayer(physics, tick >= PlayerWarmupTicks && tick < 185 ? Vector3{3, 0, 0} : Vector3{}, tick == 35);
		});
		EXPECT_GT(trace.highest, PlayerHalfHeight + 0.5f);
		EXPECT_GT(trace.last.x, 2);
		EXPECT_LT(trace.last.x, 4.7f);
		EXPECT_TRUE(physics.isGrounded());
	}

	TEST(PhysicsMotionGoldenTest, TriggerPlayerRaisesWall)
	{
		triggerWallGolden(true, "TriggerPlayerRaisesWall");
	}

	TEST(PhysicsMotionGoldenTest, TriggerRejectsNonPlayer)
	{
		triggerWallGolden(false, "TriggerRejectsNonPlayer");
	}
}
