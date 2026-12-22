#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>

#include "../../../../Common/collision/mesh_fixtures.hpp"
#include "engine/engine_runtime/engine.hpp"
#include "engine/engine_widget/engine_widget.hpp"
#include "engine/rendering/camera_component3d.hpp"
#include "engine/backend/command/draw_engine_view_command.hpp"
#include "engine/rendering/3d/ray_renderer.hpp"
#include "gpu/rendering/command/viewport_uniform_render_command.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "sparkle_test/open_gl_test_context.hpp"

TEST(RaycastGraphicsIntegrationTest, WidgetPickingRespectsLocalCoordinatesAndViewLayers)
{
	spk::Engine engine;
	spk::Entity3D cameraEntity("camera"), nearEntity("near"), farEntity("far");
	auto &camera = cameraEntity.addComponent<spk::CameraComponent3D>();
	camera.setOrthographic(-2, 2, -2, 2, 0.1f, 20);
	auto &nearBox = sparkle_test::collision::addMesh(nearEntity, sparkle_test::collision::Box{});
	auto &farBox = sparkle_test::collision::addMesh(farEntity, sparkle_test::collision::Box{});
	nearEntity.transform().place({0, 0, -3});
	farEntity.transform().place({0, 0, -6});
	nearEntity.setLayers({"raycast-near"});
	farEntity.setLayers({"raycast-far"});
	engine.addEntity(&cameraEntity);
	engine.addEntity(&nearEntity);
	engine.addEntity(&farEntity);
	auto &view = engine.addView("main", &camera, {201, 201});
	spk::EngineWidget widget("view", nullptr);
	widget.setEngine(&engine);
	widget.setGeometry({.anchor = {20, 40}, .size = {101, 101}});
	widget.activate();
	const auto first = widget.pick({50, 50});
	ASSERT_TRUE(first);
	EXPECT_EQ(first->participant.collider, &nearBox);
	EXPECT_FALSE(widget.pick({101, 50}));
	view.setLayers({"raycast-far"});
	const auto farHit = widget.pick({50, 50});
	ASSERT_TRUE(farHit);
	EXPECT_EQ(farHit->participant.collider, &farBox);
	widget.setGeometry({.anchor = {40, 20}, .size = {301, 101}});
	const auto resized = widget.pick({150, 50});
	ASSERT_TRUE(resized);
	EXPECT_EQ(resized->participant.collider, &farBox);
	view.detachCamera();
	EXPECT_FALSE(widget.pick({150, 50}));
	widget.setEngine(nullptr);
	EXPECT_FALSE(widget.pick({150, 50}));
}

TEST(RaycastGraphicsIntegrationTest, RendererCapturesImmutableWorldRayAndSupportsClear)
{
	constexpr spk::Vector2UInt size{101, 101};
	spk::Engine engine;
	spk::Entity3D cameraEntity("camera"), display("world ray");
	auto &camera = cameraEntity.addComponent<spk::CameraComponent3D>();
	camera.setOrthographic(-2, 2, -2, 2, 0.1f, 20);
	engine.addEntity(&cameraEntity);
	auto &view = engine.addView("main", &camera, size);
	view.setBackgroundColor({0, 0, 0});
	auto &renderer = display.addComponent<spk::RayRenderer>();
	display.transform().place({50, 50, 50});
	engine.addEntity(&display);
	const spk::Geometry::Ray ray({-1, 0, -3}, {1, 0, 0}, 2);
	renderer.bind(ray);
	renderer.setColor({1, 0, 0});
	EXPECT_THROW(renderer.bind(ray, -1), std::invalid_argument);
	EXPECT_THROW(renderer.setColor({-1, 0, 0}), std::invalid_argument);
	EXPECT_THROW(renderer.bind(spk::Geometry::Ray({}, {1, 0, 0})), std::invalid_argument);
	engine.refreshRenderSnapshot();
	const auto historical = engine.latestRenderSnapshot();
	ASSERT_TRUE(historical);
	renderer.clear();
	engine.refreshRenderSnapshot();
	const auto cleared = engine.latestRenderSnapshot();
	ASSERT_TRUE(cleared);
	auto &gl = sparkle_test::OpenGLTestContext::instance();
	const auto capture = [&](const auto &snapshot) {
		gl.reset(size);
		snapshot->execute(gl.renderContext());
		spk::ViewportUniformRenderCommand({.anchor = {0, 0}, .size = size}).execute(gl.renderContext());
		spk::DrawEngineViewCommand(view.output(), {.anchor = {0, 0}, .size = size}).execute(gl.renderContext());
		gl.requireNoErrors();
		return gl.capture();
	};
	const auto before = capture(historical);
	const auto after = capture(cleared);
	EXPECT_NE(before.pixels, after.pixels);
	const auto pixel = before.pixel({50, 50});
	EXPECT_GT(pixel[0], pixel[1]);
	EXPECT_GT(pixel[0], pixel[2]);
	EXPECT_EQ(after.pixel({50, 50})[0], 0);
	gl.reset();
}
