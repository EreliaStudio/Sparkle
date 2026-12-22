#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../Common/collision/shape_cast_voxel_fixture.hpp"
#include "engine/engine_runtime/engine.hpp"
#include "engine/rendering/camera_component3d.hpp"
#include "engine/backend/command/draw_engine_view_command.hpp"
#include "engine/rendering/3d/color_mesh_3d_renderer.hpp"
#include "engine/rendering/3d/ray_renderer.hpp"
#include "gpu/rendering/command/viewport_uniform_render_command.hpp"
#include "core/geometry/primitive/mesh.hpp"
#include "engine/collision/mesh_collider.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs/services.hpp"
#include "sparkle_test/keyframe_comparison.hpp"
#include "sparkle_test/open_gl_test_context.hpp"
#include "sparkle_test/paths.hpp"

namespace
{
	constexpr spk::Vector2UInt ImageSize{320, 240};
	constexpr spk::RGB Gray{0.45f, 0.48f, 0.53f};
	constexpr spk::RGB Blue{0.05f, 0.4f, 1};
	constexpr spk::RGB Orange{1, 0.5f, 0.05f};
	constexpr spk::RGB Red{1, 0.06f, 0.08f};
	constexpr spk::RGB Yellow{1, 0.9f, 0.05f};
	const std::vector<int> CaptureKeyframes{0, 16, 31};
	constexpr std::array<std::string_view, 3> RepresentativeGoldens{
		"PrimitiveSweep",
		"MeshGap",
		"ChunkColliderVoxelOpeningAndBackground"};

	[[nodiscard]] bool isCaptureKeyframe(int frame)
	{
		return std::find(CaptureKeyframes.begin(), CaptureKeyframes.end(), frame) != CaptureKeyframes.end();
	}

	[[nodiscard]] bool isRepresentativeGolden(const std::string &name)
	{
		return std::any_of(RepresentativeGoldens.begin(), RepresentativeGoldens.end(), [&](std::string_view candidate) {
			return candidate == std::string_view(name);
		});
	}

	struct Body
	{
		std::unique_ptr<spk::Entity3D> entity;
		const spk::Collider *collider;
		spk::ColorMesh3DRenderer *renderer;
	};

	class Scene
	{
	private:
		spk::Engine _engine;
		spk::Entity3D _observer{"ray observer"};
		spk::Entity3D _source{"ray camera"};
		spk::Entity3D _rayEntity{"ray display"};
		spk::Entity3D _marker{"impact marker"};
		spk::Entity3D _floor{"floor"};
		std::vector<Body> _bodies;
		spk::RayRenderer &_ray;
		spk::ColorMesh3DRenderer &_impact;
		spk::CameraComponent3D &_camera;
		spk::EngineView *_view = nullptr;

	public:
		Scene() :
			_ray(_rayEntity.addComponent<spk::RayRenderer>()),
			_impact(_marker.addComponent<spk::ColorMesh3DRenderer>()),
			_camera(_source.addComponent<spk::CameraComponent3D>())
		{
			auto &observer = _observer.addComponent<spk::CameraComponent3D>();
			const spk::Vector3 eye{7, 5, 10};
			_observer.transform().place(eye);
			_observer.transform().setRotation(spk::Quaternion::lookAt(eye, {}));
			observer.setOrthographic(-6, 6, -4.5f, 4.5f, 0.1f, 40);
			_engine.addEntity(&_observer);
			_view = &_engine.addView("preview", &observer, ImageSize);
			_view->setBackgroundColor({0.06f, 0.09f, 0.14f});
			_view->ambientLight().setColor({1, 1, 1});
			_view->ambientLight().setIntensity(1);
			_source.transform().place({0, 0, 6});
			_camera.setPerspective(1.04719755f, 1, 0.1f, 15);
			_engine.addEntity(&_source);
			_engine.addEntity(&_rayEntity);
			_impact.bind(spk::Primitive3D::sphereMesh({}, 0.09f));
			_impact.setColor(Yellow);
			_marker.deactivate();
			_engine.addEntity(&_marker);
			auto &floor = _floor.addComponent<spk::ColorMesh3DRenderer>();
			floor.bind(spk::Primitive3D::boxMesh({0, -1.65f, 0}, {12, 0.1f, 12}));
			floor.setColor({0.22f, 0.25f, 0.30f});
			_engine.addEntity(&_floor);
		}

		~Scene()
		{
			_engine.removeView("preview");
			if (_engine.viewOutput("pick"))
			{
				_engine.removeView("pick");
			}
		}

		spk::Entity3D &add(const spk::Vector3 &position, spk::Mesh3D mesh)
		{
			auto entity = std::make_unique<spk::Entity3D>("ray target");
			entity->transform().place(position);
			auto &collider = entity->addComponent<spk::MeshCollider>();
			collider.bind(spk::Geometry::Mesh::from(mesh, [](const spk::Mesh3DVertex &vertex) {
				return vertex.position;
			}));
			auto &renderer = entity->addComponent<spk::ColorMesh3DRenderer>();
			renderer.bind(std::move(mesh));
			renderer.setColor(Gray);
			_engine.addEntity(entity.get());
			_bodies.push_back({std::move(entity), &collider, &renderer});
			return *_bodies.back().entity;
		}

		void addPrimitives()
		{
			add({-2, 0, 0}, spk::Primitive3D::cubeMesh({}, 1));
			add({0, 0, 0}, spk::Primitive3D::sphereMesh({}, 0.5f));
			add({2, 0, 0}, spk::Primitive3D::capsuleMesh({}, 0.5f, 0.5f));
			add({0, 0, -2}, spk::Primitive3D::cubeMesh({}, 1));
		}

		void addMeshGap()
		{
			spk::Mesh3D::Builder builder;
			for (const float x : {-2.0f, 0.6f})
			{
				const float width = 1.4f;
				const spk::Vector3 normal{0, 0, 1};
				builder.addShape({{x, 1, 0}, normal}, {{x, -1, 0}, normal}, {{x + width, -1, 0}, normal}, {{x + width, 1, 0}, normal});
			}
			add({}, std::move(builder).build());
		}

		void addVoxelOpening()
		{
			const auto geometry = sparkle_test::shape_cast::voxelOpening();
			auto entity = std::make_unique<spk::Entity3D>("voxel chunk");
			entity->transform().place({-0.5f, -2, -0.5f});
			auto &collider = entity->addComponent<spk::MeshCollider>();
			collider.bind(geometry.depthMesh());
			spk::Mesh3D::Builder visual;
			for (const auto &vertex : geometry.opaqueMesh().vertices())
			{
				(void)visual.addVertex({vertex.position, vertex.normal});
			}
			visual.addIndices(geometry.opaqueMesh().indices());
			auto &renderer = entity->addComponent<spk::ColorMesh3DRenderer>();
			renderer.bind(std::move(visual).build());
			renderer.setColor(Gray);
			_engine.addEntity(entity.get());
			_bodies.push_back({std::move(entity), &collider, &renderer});
		}

		void useOrthographicPicking()
		{
			_camera.setOrthographic(-3.5f, 3.5f, -3.5f, 3.5f, 0.1f, 15);
		}

		spk::EngineView &addPickingView()
		{
			return _engine.addView("pick", &_camera, {201, 201});
		}

		[[nodiscard]] spk::Geometry::Ray cameraRay(int x) const
		{
			return _camera.captureCamera().ray({x, 100}, {.anchor = {0, 0}, .size = {201, 201}}).value();
		}

		std::vector<spk::RaycastHit> cast(const spk::Geometry::Ray &ray)
		{
			const auto all = spk::services(&_engine)->raycast->all(ray);
			const auto closest = spk::services(&_engine)->raycast->cast(ray);
			EXPECT_EQ(closest.has_value(), !all.empty());
			EXPECT_EQ(spk::services(&_engine)->raycast->any(ray), !all.empty());
			for (auto &body : _bodies)
			{
				body.renderer->setColor(Gray);
				for (const auto &hit : all)
				{
					if (hit.participant.collider == body.collider)
					{
						body.renderer->setColor(Orange);
					}
				}
				if (closest && closest->participant.collider == body.collider)
				{
					body.renderer->setColor(Red);
				}
			}
			if (closest)
			{
				EXPECT_EQ(closest->participant.collider, all.front().participant.collider);
				EXPECT_DOUBLE_EQ(closest->distance, all.front().distance);
				_ray.bind(ray, closest->distance);
				_ray.setColor(Red);
				_marker.transform().place(closest->point);
				_marker.activate();
			}
			else
			{
				_ray.bind(ray, 12);
				_ray.setColor(Blue);
				_marker.deactivate();
			}
			return all;
		}

		[[nodiscard]] sparkle_test::FramebufferImage capture()
		{
			auto &gl = sparkle_test::OpenGLTestContext::instance();
			gl.reset(ImageSize);
			_engine.refreshRenderSnapshot();
			const auto snapshot = _engine.latestRenderSnapshot();
			if (!snapshot)
			{
				throw std::runtime_error("Missing raycast preview snapshot");
			}
			snapshot->execute(gl.renderContext());
			spk::ViewportUniformRenderCommand({.anchor = {0, 0}, .size = ImageSize}).execute(gl.renderContext());
			spk::DrawEngineViewCommand(_view->output(), {.anchor = {0, 0}, .size = ImageSize}).execute(gl.renderContext());
			gl.requireNoErrors();
			return gl.capture();
		}
	};

	void compare(const std::string &name, const std::vector<sparkle_test::FramebufferImage> &frames)
	{
		if (!isRepresentativeGolden(name))
		{
			sparkle_test::OpenGLTestContext::instance().reset();
			return;
		}
		const auto category = std::filesystem::path("rendering/raycast");
		sparkle_test::KeyframeComparisonOptions options;
		options.image.rgbTolerance = 24;
		options.image.alphaTolerance = 8;
		options.maximumDifferentPixelsPerFrame = 150;
		const auto result = sparkle_test::compareKeyframes(category, name, frames, CaptureKeyframes, options);
		EXPECT_EQ(result.expectedKeyframes, result.actualKeyframes);
		EXPECT_TRUE(result.matches) << "Missing or different raycast keyframes: " << name;
		sparkle_test::OpenGLTestContext::instance().reset();
	}

	int step(int frame)
	{
		return frame <= 16 ? frame : 32 - frame;
	}
}

TEST(RaycastGoldenTest, PrimitiveSweepAndOcclusion)
{
	Scene scene;
	scene.addPrimitives();
	std::vector<sparkle_test::FramebufferImage> frames;
	bool sawMiss = false, sawMultiple = false;
	for (int frame = 0; frame < 32; ++frame)
	{
		SCOPED_TRACE(frame);
		const float x = -3.2f + 0.4f * step(frame);
		const auto hits = scene.cast(spk::Geometry::Ray({x, 0, 5}, {0, 0, -1}, 10));
		sawMiss |= hits.empty();
		sawMultiple |= hits.size() == 2;
		if (step(frame) == 8)
		{
			ASSERT_EQ(hits.size(), 2u);
			EXPECT_NEAR(hits[0].distance, 4.5, 1e-5);
		}
		if (isCaptureKeyframe(frame))
		{
			frames.push_back(scene.capture());
		}
	}
	EXPECT_TRUE(sawMiss);
	EXPECT_TRUE(sawMultiple);
	EXPECT_NE(frames.front().pixels, frames[1].pixels);
	compare("PrimitiveSweep", frames);
}

TEST(RaycastGoldenTest, MeshGapRejectsBoundsOnlyHits)
{
	Scene scene;
	scene.addMeshGap();
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < 32; ++frame)
	{
		SCOPED_TRACE(frame);
		const float x = -3.0f + 0.375f * step(frame);
		const auto hits = scene.cast(spk::Geometry::Ray({x, 0, 5}, {0, 0, -1}, 10));
		if (step(frame) == 8)
		{
			EXPECT_TRUE(hits.empty());
		}
		if (step(frame) == 4 || step(frame) == 12)
		{
			ASSERT_EQ(hits.size(), 1u);
			EXPECT_DOUBLE_EQ(hits[0].distance, 5);
		}
		if (isCaptureKeyframe(frame))
		{
			frames.push_back(scene.capture());
		}
	}
	EXPECT_NE(frames.front().pixels, frames[1].pixels);
	compare("MeshGap", frames);
}

TEST(RaycastGoldenTest, PerspectivePickingFromSecondCamera)
{
	Scene scene;
	scene.addPrimitives();
	auto &view = scene.addPickingView();
	std::vector<sparkle_test::FramebufferImage> frames;
	bool sawHit = false, sawMiss = false;
	for (int frame = 0; frame < 32; ++frame)
	{
		SCOPED_TRACE(frame);
		const int x = 4 + 12 * step(frame);
		const auto ray = scene.cameraRay(x);
		const auto hits = scene.cast(ray);
		const auto picked = view.pick({x, 100}, {.anchor = {0, 0}, .size = {201, 201}});
		ASSERT_EQ(picked.has_value(), !hits.empty());
		sawHit |= picked.has_value();
		sawMiss |= !picked;
		if (picked)
		{
			EXPECT_EQ(picked->participant.collider, hits.front().participant.collider);
			EXPECT_DOUBLE_EQ(picked->distance, hits.front().distance);
		}
		if (isCaptureKeyframe(frame))
		{
			frames.push_back(scene.capture());
		}
	}
	EXPECT_TRUE(sawHit);
	EXPECT_TRUE(sawMiss);
	EXPECT_NE(frames.front().pixels, frames[1].pixels);
	compare("PerspectivePicking", frames);
}

TEST(RaycastGoldenTest, OrthographicPickingFromSecondCamera)
{
	Scene scene;
	scene.addPrimitives();
	scene.useOrthographicPicking();
	auto &view = scene.addPickingView();
	std::vector<sparkle_test::FramebufferImage> frames;
	bool sawHit = false, sawMiss = false;
	for (int frame = 0; frame < 32; ++frame)
	{
		SCOPED_TRACE(frame);
		const int x = 4 + 12 * step(frame);
		const auto hits = scene.cast(scene.cameraRay(x));
		const auto picked = view.pick({x, 100}, {.anchor = {0, 0}, .size = {201, 201}});
		ASSERT_EQ(picked.has_value(), !hits.empty());
		sawHit |= picked.has_value();
		sawMiss |= !picked;
		if (picked)
		{
			EXPECT_EQ(picked->participant.collider, hits.front().participant.collider);
			EXPECT_DOUBLE_EQ(picked->distance, hits.front().distance);
		}
		if (isCaptureKeyframe(frame))
		{
			frames.push_back(scene.capture());
		}
	}
	EXPECT_TRUE(sawHit);
	EXPECT_TRUE(sawMiss);
	EXPECT_NE(frames.front().pixels, frames[1].pixels);
	compare("OrthographicPicking", frames);
}

TEST(RaycastGoldenTest, VoxelOpeningAndBackground)
{
	Scene scene;
	scene.addVoxelOpening();
	scene.add({0, 0, -2}, spk::Primitive3D::cubeMesh({}, 1));
	std::vector<sparkle_test::FramebufferImage> frames;
	for (int frame = 0; frame < 32; ++frame)
	{
		SCOPED_TRACE(frame);
		const float y = -2.0f + 0.25f * step(frame);
		const auto hits = scene.cast(spk::Geometry::Ray({0, y, 5}, {0, 0, -1}, 10));
		if (step(frame) == 2 || step(frame) == 14)
		{
			ASSERT_FALSE(hits.empty());
			EXPECT_NEAR(hits.front().distance, 4.5, 1e-5);
		}
		if (step(frame) == 8)
		{
			ASSERT_EQ(hits.size(), 1u);
			EXPECT_NEAR(hits.front().distance, 6.5, 1e-5);
		}
		if (isCaptureKeyframe(frame))
		{
			frames.push_back(scene.capture());
		}
	}
	compare("ChunkColliderVoxelOpeningAndBackground", frames);
}
