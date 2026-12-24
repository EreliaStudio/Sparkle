#include <gtest/gtest.h>

#include <concepts>
#include <memory>
#include <string>
#include <vector>

#include "application/input/device_context.hpp"
#include "application/input/keyboard.hpp"
#include "application/input/mouse.hpp"
#include "engine/engine.hpp"
#include "engine/rendering/camera_component3d.hpp"
#include "engine/rendering/rendering_system.hpp"
#include "engine/rendering/3d/rendering_behaviour.hpp"
#include "engine/rendering/3d/rendering_component.hpp"
#include "engine/rendering/3d/rendering_entity.hpp"
#include "gpu/rendering/render_context.hpp"
#include "gpu/rendering/render_command.hpp"
#include "core/runtime/update_context.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs/simulation.hpp"

static_assert(std::derived_from<spk::Engine, spk::Simulation>);
static_assert(std::derived_from<spk::RenderingComponent3D, spk::EngineView::Contributor>);
static_assert(std::derived_from<spk::RenderingBehaviour3D, spk::EngineView::Contributor>);
static_assert(std::derived_from<spk::RenderingEntity3D, spk::EngineView::Contributor>);
static_assert(std::derived_from<spk::RenderingSystem, spk::EngineView::Contributor>);

namespace
{
	class MarkCommand final : public spk::RenderCommand
	{
	private:
		std::vector<std::string> *_log;
		std::string _name;

	public:
		MarkCommand(
			std::vector<std::string> &log,
			std::string name) :
			_log(&log),
			_name(std::move(name))
		{
		}

		void execute(spk::RenderContext &) const override
		{
			_log->push_back(_name);
		}
	};

	template <typename TBase>
	class RenderingProbe : public TBase
	{
	private:
		std::string _marker;

	public:
		std::size_t deviceUpdates = 0;
		std::size_t keyEvents = 0;
		std::vector<std::string> *renderLog = nullptr;

		explicit RenderingProbe(const std::string &name) :
			TBase(name),
			_marker(name)
		{
		}

	protected:
		void _updateState(
			spk::UpdateContext &,
			spk::DeviceContext &) override
		{
			++deviceUpdates;
		}

		void _onKeyPressedEvent(spk::KeyPressedEvent &) override
		{
			++keyEvents;
		}

		void buildViewRenderSnapshot(
			spk::RenderSnapshot::Builder &builder, const spk::EngineView::CaptureContext &) override
		{
			if (renderLog != nullptr)
			{
				builder.renderPass(spk::EngineView::OpaquePassKey)
					.emplace<MarkCommand>(*renderLog, _marker);
			}
		}
	};

	using ProbeEntity = RenderingProbe<spk::RenderingEntity3D>;
	using ProbeComponent = RenderingProbe<spk::RenderingComponent3D>;
	using ProbeBehaviour = RenderingProbe<spk::RenderingBehaviour3D>;
	using ProbeSystem = RenderingProbe<spk::RenderingSystem>;

	class MutatingSystem : public spk::RenderingSystem
	{
	public:
		std::function<void()> callback;
		std::size_t updates = 0;

		using RenderingSystem::RenderingSystem;

	protected:
		void _updateState(
			spk::UpdateContext &,
			spk::DeviceContext &) override
		{
			++updates;
			if (callback)
			{
				callback();
			}
		}
	};

	class ReplaceableSystem final : public MutatingSystem
	{
	public:
		using MutatingSystem::MutatingSystem;
	};
}

TEST(RenderingEngineTest, GraphicalExtensionsReuseTheCoreEngineObjects)
{
	spk::Engine engine;
	ProbeEntity entity("entity");
	auto &component = entity.addComponent<ProbeComponent>("component");
	auto &behaviour = entity.addBehaviour<ProbeBehaviour>("behaviour");
	auto &system = engine.addSystem<ProbeSystem>("system");
	engine.addEntity(&entity);

	spk::Keyboard keyboard;
	spk::Mouse mouse;
	spk::Controller inputController;
	spk::UpdateContext updateContext{};
	spk::DeviceContext deviceContext{
		.keyboard = keyboard,
		.mouse = mouse,
		.controller = inputController};

	engine.updateState(updateContext, deviceContext);

	EXPECT_EQ(entity.deviceUpdates, 1u);
	EXPECT_EQ(component.deviceUpdates, 1u);
	EXPECT_EQ(behaviour.deviceUpdates, 1u);
	EXPECT_EQ(system.deviceUpdates, 1u);
	EXPECT_EQ(entity.context(), &engine);
	EXPECT_EQ(component.context(), &engine);
	EXPECT_EQ(behaviour.context(), &engine);
	EXPECT_EQ(system.engine(), &engine);
}

TEST(RenderingEngineTest, EventsReachOnlyRenderingExtensions)
{
	spk::Engine engine;
	ProbeEntity entity("entity");
	auto &component = entity.addComponent<ProbeComponent>("component");
	auto &behaviour = entity.addBehaviour<ProbeBehaviour>("behaviour");
	auto &system = engine.addSystem<ProbeSystem>("system");
	engine.addEntity(&entity);

	spk::Keyboard keyboard;
	spk::KeyPressedRecord record{};
	record.key = spk::Keyboard::A;
	spk::KeyPressedEvent event(record, keyboard);
	engine.dispatch(event);

	EXPECT_EQ(entity.keyEvents, 1u);
	EXPECT_EQ(component.keyEvents, 1u);
	EXPECT_EQ(behaviour.keyEvents, 1u);
	EXPECT_EQ(system.keyEvents, 1u);
}

TEST(RenderingEngineTest, SnapshotCollectsEveryRenderingExtension)
{
	spk::Engine engine;
	spk::Entity3D cameraEntity("camera");
	auto &camera = cameraEntity.addComponent<spk::CameraComponent3D>();
	engine.addEntity(&cameraEntity);
	engine.addView("test", &camera, {64, 64});
	ProbeEntity entity("entity");
	auto &component = entity.addComponent<ProbeComponent>("component");
	auto &behaviour = entity.addBehaviour<ProbeBehaviour>("behaviour");
	auto &system = engine.addSystem<ProbeSystem>("system");
	engine.addEntity(&entity);

	std::vector<std::string> log;
	entity.renderLog = &log;
	component.renderLog = &log;
	behaviour.renderLog = &log;
	system.renderLog = &log;

	engine.refreshRenderSnapshot();
	spk::WindowSurface surface{"engine-snapshot-test"};
	spk::RenderContext renderContext{surface};
	engine.latestRenderSnapshot()->execute(renderContext);

	EXPECT_EQ(
		log,
		(std::vector<std::string>{
			"entity",
			"component",
			"behaviour",
			"system"}));
}

TEST(RenderingEngineTest, SystemTraversalRemainsStableDuringMutation)
{
	spk::Engine engine;
	auto &controller = engine.addSystem<MutatingSystem>("controller");
	auto &removed = engine.addSystem<ReplaceableSystem>("removed");
	ReplaceableSystem *added = nullptr;
	bool mutated = false;

	controller.callback = [&]() {
		if (mutated)
		{
			return;
		}

		mutated = true;
		engine.removeSystem(removed);
		added = &engine.addSystem<ReplaceableSystem>("added");
	};

	spk::UpdateContext updateContext{};
	spk::Keyboard keyboard;
	spk::Mouse mouse;
	spk::Controller inputController;
	spk::DeviceContext deviceContext{.keyboard = keyboard, .mouse = mouse, .controller = inputController};
	engine.updateState(updateContext, deviceContext);

	ASSERT_NE(added, nullptr);
	EXPECT_TRUE(added->isActive());
	EXPECT_EQ(controller.updates, 1u);
	EXPECT_EQ(added->updates, 0u);

	engine.updateState(updateContext, deviceContext);
	EXPECT_EQ(controller.updates, 2u);
	EXPECT_EQ(added->updates, 1u);
}

TEST(RenderingEngineTest, InactiveObjectsAreSkippedByGraphicalContracts)
{
	spk::Engine engine;
	spk::Entity3D cameraEntity("camera");
	auto &camera = cameraEntity.addComponent<spk::CameraComponent3D>();
	engine.addEntity(&cameraEntity);
	engine.addView("test", &camera, {64, 64});
	ProbeEntity entity("entity");
	auto &component = entity.addComponent<ProbeComponent>("component");
	auto &behaviour = entity.addBehaviour<ProbeBehaviour>("behaviour");
	auto &system = engine.addSystem<ProbeSystem>("system");
	engine.addEntity(&entity);
	entity.deactivate();
	system.deactivate();

	spk::UpdateContext updateContext{};
	spk::Keyboard keyboard;
	spk::Mouse mouse;
	spk::Controller inputController;
	spk::DeviceContext deviceContext{.keyboard = keyboard, .mouse = mouse, .controller = inputController};
	engine.updateState(updateContext, deviceContext);

	std::vector<std::string> log;
	entity.renderLog = &log;
	component.renderLog = &log;
	behaviour.renderLog = &log;
	system.renderLog = &log;
	engine.refreshRenderSnapshot();
	spk::WindowSurface surface{"engine-snapshot-test"};
	spk::RenderContext renderContext{surface};
	engine.latestRenderSnapshot()->execute(renderContext);

	EXPECT_EQ(entity.deviceUpdates, 0u);
	EXPECT_EQ(component.deviceUpdates, 0u);
	EXPECT_EQ(behaviour.deviceUpdates, 0u);
	EXPECT_EQ(system.deviceUpdates, 0u);
	EXPECT_TRUE(log.empty());
}

TEST(RenderingEngineTest, DerivedEngineSharesItsLogicalSystemsAndEntityTree)
{
	spk::Engine engine;
	spk::Simulation &base = engine;
	ProbeEntity entity("entity");
	base.addEntity(&entity);
	EXPECT_EQ(entity.context(), &base);
	EXPECT_EQ(entity.parent(), &base.root());
	EXPECT_EQ(&base.root(), &engine.root());
}
