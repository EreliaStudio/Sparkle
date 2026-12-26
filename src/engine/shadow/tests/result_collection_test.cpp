#include <gtest/gtest.h>

#include <GL/glew.h>
#ifdef _WIN32
#	include <Windows.h>
#else
#	include <unistd.h>
#endif

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "application/window.hpp"
#include "engine/engine.hpp"
#include "engine/light/channel.hpp"
#include "engine/rendering/camera_component3d.hpp"
#include "engine/rendering/rendering_behaviour.hpp"
#include "engine/shadow_data/result.hpp"
#include "engine/shadow_data/result_collection.hpp"
#include "gpu/opengl/cube_map.hpp"
#include "kernel/window.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/light/directional.hpp"
#include "engine/light/point.hpp"
#include "engine/light/selection.hpp"

namespace
{
	[[nodiscard]] std::string uniqueClassName()
	{
		static std::atomic_uint64_t counter = 0;
#ifdef _WIN32
		return "Sparkle_ResultCollection_" + std::to_string(::GetCurrentProcessId()) + "_" +
			   std::to_string(counter.fetch_add(1));
#else
		return "Sparkle_ResultCollection_" + std::to_string(::getpid()) + "_" +
			   std::to_string(counter.fetch_add(1));
#endif
	}

	struct HiddenFrame
	{
		spk::Kernel::Window::Class registration{uniqueClassName()};
		spk::Window::Native native{"shadow-results-frame"};

		HiddenFrame()
		{
			spk::Kernel::Window::CreationInfo info;
			info.title = "Shadow result surface";
			info.width = 32;
			info.height = 32;
			info.visible = false;
			native.window().create(registration, info);
		}

		~HiddenFrame()
		{
			try
			{
				native.window().destroy();
			} catch (...)
			{
			}
		}
	};

	struct Scene
	{
		spk::Engine engine;
		spk::Entity3D cameraEntity{"camera"};
		spk::CameraComponent3D &camera = cameraEntity.addComponent<spk::CameraComponent3D>();
		std::vector<std::unique_ptr<spk::Entity3D>> lightEntities;

		Scene()
		{
			engine.addEntity(&cameraEntity);
		}

		~Scene()
		{
			for (auto &light : lightEntities)
			{
				engine.removeEntity(light.get());
			}
			engine.removeEntity(&cameraEntity);
		}

		spk::EngineView &addView(std::string name = "main")
		{
			return engine.addView(std::move(name), &camera, {64, 64});
		}

		spk::Light::Directional &addDirectional()
		{
			auto lightEntity = std::make_unique<spk::Entity3D>("directional");
			auto &light = lightEntity->addComponent<spk::Light::Directional>();
			engine.addEntity(lightEntity.get());
			lightEntities.push_back(std::move(lightEntity));
			return light;
		}

		spk::Light::Point &addPoint()
		{
			auto lightEntity = std::make_unique<spk::Entity3D>("point");
			auto &light = lightEntity->addComponent<spk::Light::Point>();
			light.setRange(8.0f);
			light.setCastsShadows(true);
			light.setShadowResolution(64);
			engine.addEntity(lightEntity.get());
			lightEntities.push_back(std::move(lightEntity));
			return light;
		}
	};

	[[nodiscard]] spk::ShadowMap::Result::Entry makeMap(
		const spk::Light::Selection::Entry &light,
		std::uint64_t generation,
		std::uint64_t captureOrdinal)
	{
		spk::ShadowMap::Result::Entry result;
		result.registrationOrder = light.registrationOrder;
		result.admission = light.admission;
		result.generation = generation;
		result.captureOrdinal = captureOrdinal;
		result.light = light;
		spk::Texture texture;
		result.depthTexture = texture.handle();
		result.resolution = light.shadowResolution;
		return result;
	}

	struct CaptureProbe : spk::RenderingBehaviour
	{
		std::function<void(const spk::EngineView::CaptureContext &)> onCapture;

		void buildViewRenderSnapshot(
			spk::RenderSnapshot::Builder &,
			const spk::EngineView::CaptureContext &context) override
		{
			if (onCapture)
			{
				onCapture(context);
			}
		}
	};
}

TEST(GraphicsShadowResultCollection, TwoSurfacesAndRecreatedSurfaceWithSameNameNeverShareSlots)
{
	Scene scene;
	auto &view = scene.addView();
	scene.addDirectional();
	scene.engine.refreshRenderSnapshot();
	const auto selection = view.lightChannel().current();
	ASSERT_NE(selection, nullptr);
	ASSERT_EQ(selection->directional.size(), 1u);
	const auto light = selection->directional.front();

	HiddenFrame firstFrame;
	HiddenFrame secondFrame;
	spk::WindowSurface first("same-window-name");
	spk::WindowSurface second("same-window-name");
	first.create(firstFrame.native.window());
	second.create(secondFrame.native.window());
	ASSERT_NE(first.identity(), second.identity());
	EXPECT_TRUE(first.identity().hasRFCVariant());
	EXPECT_EQ(first.identity().version(), 4u);
	EXPECT_FALSE(first.identity().isNull());
	EXPECT_EQ(view.shadowResultCollection().acquireLatest(first), nullptr);
	EXPECT_EQ(view.shadowResultCollection().acquireLatest(second), nullptr);

	ASSERT_TRUE(view.shadowResultCollection().publishShadowResult(first, makeMap(light, 1, selection->captureOrdinal), view.lightChannel()));
	auto firstResult = view.shadowResultCollection().acquireLatest(first);
	ASSERT_NE(firstResult, nullptr);
	ASSERT_EQ(firstResult->entries.size(), 1u);
	EXPECT_EQ(view.shadowResultCollection().acquireLatest(second), nullptr);

	ASSERT_TRUE(view.shadowResultCollection().publishShadowResult(second, makeMap(light, 2, selection->captureOrdinal), view.lightChannel()));
	auto secondResult = view.shadowResultCollection().acquireLatest(second);
	ASSERT_NE(secondResult, nullptr);
	EXPECT_EQ(secondResult->entries.at(light.registrationOrder).generation, 2u);
	EXPECT_EQ(firstResult->entries.at(light.registrationOrder).generation, 1u);

	first.destroy();
	EXPECT_EQ(view.shadowResultCollection().acquireLatest(first), nullptr);
	ASSERT_NE(view.shadowResultCollection().acquireLatest(second), nullptr);
	HiddenFrame replacementFrame;
	spk::WindowSurface replacement("same-window-name");
	replacement.create(replacementFrame.native.window());
	EXPECT_NE(replacement.identity(), first.identity());
	EXPECT_EQ(view.shadowResultCollection().acquireLatest(replacement), nullptr);
	EXPECT_FALSE(view.shadowResultCollection().resolveShadowResult(first, light, selection->captureOrdinal, view.lightChannel()).has_value());
	EXPECT_TRUE(view.shadowResultCollection().resolveShadowResult(second, light, selection->captureOrdinal, view.lightChannel()).has_value());
	EXPECT_EQ(firstResult->entries.at(light.registrationOrder).generation, 1u);
	replacement.destroy();
	second.destroy();
}

TEST(GraphicsShadowResultCollection, CopyMergePreservesOtherLightsAndReadersOfHistoricalValues)
{
	Scene scene;
	auto &view = scene.addView();
	scene.addDirectional();
	scene.addDirectional();
	scene.engine.refreshRenderSnapshot();
	const auto selection = view.lightChannel().current();
	ASSERT_NE(selection, nullptr);
	ASSERT_EQ(selection->directional.size(), 2u);
	const auto first = selection->directional[0];
	const auto second = selection->directional[1];

	HiddenFrame frame;
	spk::WindowSurface surface("merge");
	surface.create(frame.native.window());
	auto &channel = view.lightChannel();
	auto &results = view.shadowResultCollection();
	ASSERT_TRUE(results.publishShadowResult(surface, makeMap(first, 1, selection->captureOrdinal), channel));
	auto held = results.acquireLatest(surface);
	ASSERT_NE(held, nullptr);
	ASSERT_EQ(held->entries.size(), 1u);
	ASSERT_TRUE(results.publishShadowResult(surface, makeMap(second, 3, selection->captureOrdinal), channel));
	auto merged = results.acquireLatest(surface);
	ASSERT_NE(merged, nullptr);
	EXPECT_EQ(merged->entries.size(), 2u);
	EXPECT_EQ(held->entries.size(), 1u);
	EXPECT_EQ(merged->entries.at(first.registrationOrder).generation, 1u);
	EXPECT_EQ(merged->entries.at(second.registrationOrder).generation, 3u);

	EXPECT_FALSE(results.publishShadowResult(surface, makeMap(first, 1, selection->captureOrdinal), channel));
	EXPECT_FALSE(results.publishShadowResult(surface, makeMap(second, 2, selection->captureOrdinal), channel));
	EXPECT_EQ(results.acquireLatest(surface).get(), merged.get());
	ASSERT_TRUE(results.publishShadowResult(surface, makeMap(first, 2, selection->captureOrdinal), channel));
	auto newer = results.acquireLatest(surface);
	ASSERT_NE(newer, nullptr);
	EXPECT_EQ(newer->entries.at(second.registrationOrder).generation, 3u);
	EXPECT_EQ(merged->entries.at(first.registrationOrder).generation, 1u);
	EXPECT_EQ(newer->entries.at(first.registrationOrder).generation, 2u);
	surface.destroy();
}

TEST(GraphicsShadowResultCollection, FutureCaptureIsInvisibleToHistoricalSnapshotsAndRevocationBlocksPublication)
{
	Scene scene;
	auto &view = scene.addView();
	auto &component = scene.addDirectional();
	scene.engine.refreshRenderSnapshot();
	const auto selection = view.lightChannel().current();
	ASSERT_NE(selection, nullptr);
	ASSERT_EQ(selection->directional.size(), 1u);
	const auto light = selection->directional.front();

	HiddenFrame frame;
	spk::WindowSurface surface("historical");
	surface.create(frame.native.window());
	auto &channel = view.lightChannel();
	auto &results = view.shadowResultCollection();
	const auto futureOrdinal = selection->captureOrdinal + 1;
	ASSERT_TRUE(results.publishShadowResult(surface, makeMap(light, 1, futureOrdinal), channel));
	EXPECT_FALSE(results.resolveShadowResult(surface, light, selection->captureOrdinal, channel).has_value());
	EXPECT_TRUE(results.resolveShadowResult(surface, light, futureOrdinal, channel).has_value());

	component.setCastsShadows(false);
	EXPECT_FALSE(results.resolveShadowResult(surface, light, futureOrdinal, channel).has_value());
	EXPECT_FALSE(results.publishShadowResult(surface, makeMap(light, 2, futureOrdinal), channel));
	const auto previous = results.acquireLatest(surface);
	ASSERT_NE(previous, nullptr);
	EXPECT_EQ(previous->entries.at(light.registrationOrder).generation, 1u);

	scene.engine.refreshRenderSnapshot();
	EXPECT_FALSE(results.publishShadowResult(surface, makeMap(light, 2, futureOrdinal), channel));
	EXPECT_EQ(results.acquireLatest(surface).get(), previous.get());
	surface.destroy();
}

TEST(GraphicsShadowResultCollection, ThrowingSurfaceCallbackDoesNotPreventEntryClosureAndOtherSurface)
{
	Scene scene;
	auto &view = scene.addView();
	scene.addDirectional();
	scene.engine.refreshRenderSnapshot();
	const auto selection = view.lightChannel().current();
	ASSERT_NE(selection, nullptr);
	const auto light = selection->directional.front();

	HiddenFrame firstFrame;
	HiddenFrame secondFrame;
	spk::WindowSurface first("throw-first");
	spk::WindowSurface second("still-ready");
	first.create(firstFrame.native.window());
	second.create(secondFrame.native.window());
	std::vector<int> callbacks;
	auto throwing = first.subscribeToDestruction([&] {
		callbacks.push_back(1);
		throw std::runtime_error("expected close failure");
	});
	ASSERT_TRUE(view.shadowResultCollection().publishShadowResult(first, makeMap(light, 1, selection->captureOrdinal), view.lightChannel()));
	ASSERT_TRUE(view.shadowResultCollection().publishShadowResult(second, makeMap(light, 1, selection->captureOrdinal), view.lightChannel()));
	auto next = first.subscribeToDestruction([&] {
		callbacks.push_back(2);
		EXPECT_EQ(view.shadowResultCollection().acquireLatest(first), nullptr);
	});
	EXPECT_THROW(first.destroy(), std::runtime_error);
	EXPECT_EQ(first.lifeCycle(), spk::WindowLifeCycle::Released);
	EXPECT_EQ(callbacks, (std::vector<int>{1, 2}));
	EXPECT_EQ(view.shadowResultCollection().acquireLatest(first), nullptr);
	EXPECT_FALSE(view.shadowResultCollection().publishShadowResult(first, makeMap(light, 2, selection->captureOrdinal), view.lightChannel()));
	EXPECT_NE(view.shadowResultCollection().acquireLatest(second), nullptr);
	EXPECT_NO_THROW(first.destroy());
	second.destroy();
}

TEST(GraphicsShadowResultCollection, RemovingViewClosesChannelWithoutClearingItsRetainedSlot)
{
	Scene scene;
	auto &view = scene.addView();
	scene.addDirectional();
	std::shared_ptr<spk::Light::Channel> captured;
	std::shared_ptr<spk::ShadowMap::ResultCollection> capturedResults;
	auto &probe = scene.engine.root().addBehaviour<CaptureProbe>();
	probe.onCapture = [&](const spk::EngineView::CaptureContext &context) {
		captured = context.lightChannel;
		capturedResults = context.shadowResultCollection;
	};
	scene.engine.refreshRenderSnapshot();
	ASSERT_NE(captured, nullptr);
	ASSERT_NE(capturedResults, nullptr);
	const auto selected = view.lightChannel().current();
	ASSERT_NE(selected, nullptr);
	ASSERT_EQ(selected->directional.size(), 1u);
	HiddenFrame frame;
	spk::WindowSurface surface("view-retained");
	surface.create(frame.native.window());
	ASSERT_TRUE(capturedResults->publishShadowResult(surface, makeMap(selected->directional.front(), 1, selected->captureOrdinal), *captured));
	auto held = capturedResults->acquireLatest(surface);
	ASSERT_NE(held, nullptr);

	std::weak_ptr<spk::Light::Channel> weak = captured;
	scene.engine.removeView("main");
	EXPECT_TRUE(captured->isClosed());
	EXPECT_FALSE(capturedResults->publishShadowResult(surface, makeMap(selected->directional.front(), 2, selected->captureOrdinal), *captured));
	EXPECT_FALSE(capturedResults->resolveShadowResult(surface, selected->directional.front(), selected->captureOrdinal, *captured).has_value());
	EXPECT_EQ(capturedResults->acquireLatest(surface).get(), held.get());
	EXPECT_EQ(held->entries.size(), 1u);

	scene.engine.refreshRenderSnapshot();
	captured.reset();
	capturedResults.reset();
	EXPECT_TRUE(weak.expired());
	EXPECT_EQ(held->entries.size(), 1u);
	surface.destroy();
}

// Point shadow results use the same per-Surface publication and admission
// contract as PR22, but carry six immutable cubemap faces.
TEST(GraphicsShadowResultCollection, PointCubeGenerationsStayIsolatedPerSurfaceAndHistoricalCapture)
{
	Scene scene;
	auto &view = scene.addView();
	auto &point = scene.addPoint();
	scene.engine.refreshRenderSnapshot();
	const auto selection = view.lightChannel().current();
	ASSERT_NE(selection, nullptr);
	ASSERT_EQ(selection->local.size(), 1u);
	const auto light = selection->local.front();
	ASSERT_EQ(light.type, spk::Light::Selection::Type::Point);

	HiddenFrame firstFrame;
	HiddenFrame secondFrame;
	spk::WindowSurface first("point-cube-one");
	spk::WindowSurface second("point-cube-two");
	first.create(firstFrame.native.window());
	second.create(secondFrame.native.window());

	const auto makePointMap = [&](std::uint64_t generation) {
		auto entry = makeMap(light, generation, selection->captureOrdinal);
		spk::CubeMap cube(64);
		entry.depthTexture = cube.handle();
		entry.faceCount = 6;
		return entry;
	};
	auto &channel = view.lightChannel();
	auto &results = view.shadowResultCollection();
	ASSERT_TRUE(results.publishShadowResult(first, makePointMap(1), channel));
	const auto held = results.acquireLatest(first);
	ASSERT_NE(held, nullptr);
	ASSERT_TRUE(results.publishShadowResult(second, makePointMap(1), channel));
	const auto other = results.acquireLatest(second);
	ASSERT_NE(other, nullptr);
	ASSERT_TRUE(results.publishShadowResult(first, makePointMap(2), channel));
	const auto newer = results.acquireLatest(first);
	ASSERT_NE(newer, nullptr);
	EXPECT_EQ(held->entries.at(light.registrationOrder).faceCount, 6u);
	EXPECT_EQ(held->entries.at(light.registrationOrder).generation, 1u);
	EXPECT_EQ(newer->entries.at(light.registrationOrder).generation, 2u);
	EXPECT_EQ(other->entries.at(light.registrationOrder).generation, 1u);
	EXPECT_NE(
		newer->entries.at(light.registrationOrder).depthTexture.identifier(),
		held->entries.at(light.registrationOrder).depthTexture.identifier());
	EXPECT_TRUE(results.resolveShadowResult(first, light, selection->captureOrdinal, channel).has_value());
	EXPECT_TRUE(results.resolveShadowResult(second, light, selection->captureOrdinal, channel).has_value());
	EXPECT_FALSE(results.publishShadowResult(first, makePointMap(1), channel));

	point.setCastsShadows(false);
	EXPECT_FALSE(results.resolveShadowResult(first, light, selection->captureOrdinal, channel).has_value());
	EXPECT_FALSE(results.publishShadowResult(first, makePointMap(3), channel));
	EXPECT_EQ(results.acquireLatest(first).get(), newer.get());
	first.destroy();
	second.destroy();
}
