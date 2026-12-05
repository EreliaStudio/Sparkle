#include <gtest/gtest.h>

#include <chrono>
#include <functional>
#include <memory>
#include <type_traits>

#include "core/context/update_context.hpp"
#include "engine/behaviour.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/system.hpp"
#include "engine/transform3d.hpp"
#include "math/vector3.hpp"

namespace
{
	class CountingBehaviour final : public spk::Behaviour
	{
	public:
		std::size_t updates = 0;

	protected:
		void _updateState(spk::UpdateContext &) override
		{
			++updates;
		}
	};

	class CallbackBehaviour final : public spk::Behaviour
	{
	public:
		std::function<void()> callback;

	protected:
		void _updateState(spk::UpdateContext &) override
		{
			if (callback)
			{
				callback();
			}
		}
	};

	class CountingSystem final : public spk::System
	{
	public:
		std::size_t updates = 0;

	protected:
		void _updateState(spk::UpdateContext &) override
		{
			++updates;
		}
	};

	class CallbackSystem final : public spk::System
	{
	public:
		std::function<void()> callback;
		std::size_t updates = 0;

	protected:
		void _updateState(spk::UpdateContext &) override
		{
			++updates;
			if (callback)
			{
				callback();
			}
		}
	};
}

TEST(CoreEngineTest, EntityBehaviourAndSystemShareOneHeadlessUpdateMechanism)
{
	spk::EngineHeadless engine;
	spk::Entity3D entity("Server entity");
	auto &behaviour = entity.addBehaviour<CountingBehaviour>();
	auto &system = engine.addSystem<CountingSystem>();

	entity.transform().place({1.0f, 2.0f, 3.0f});
	engine.addEntity(&entity);

	spk::UpdateContext context{
		.time = std::chrono::seconds(4),
		.deltaTime = std::chrono::milliseconds(16)};
	engine.updateState(context);

	EXPECT_EQ(behaviour.updates, 1u);
	EXPECT_EQ(system.updates, 1u);
	EXPECT_EQ(entity.transform().position(), spk::Vector3(1.0f, 2.0f, 3.0f));
	EXPECT_EQ(entity.context(), &engine);
	EXPECT_EQ(entity.parent(), &engine.root());
}

TEST(CoreEngineTest, InactiveCoreObjectsDoNotUpdate)
{
	spk::EngineHeadless engine;
	spk::Entity entity("Entity");
	auto &behaviour = entity.addBehaviour<CountingBehaviour>();
	auto &system = engine.addSystem<CountingSystem>();
	engine.addEntity(&entity);

	entity.deactivate();
	system.deactivate();

	spk::UpdateContext context{};
	engine.updateState(context);

	EXPECT_EQ(behaviour.updates, 0u);
	EXPECT_EQ(system.updates, 0u);
}

TEST(CoreEngineTest, SystemTraversalRemainsStableDuringMutation)
{
	spk::EngineHeadless engine;
	auto &controller = engine.addSystem<CallbackSystem>();
	auto &removed = engine.addSystem<CountingSystem>();
	CountingSystem *added = nullptr;
	bool mutated = false;

	controller.callback = [&]() {
		if (mutated)
		{
			return;
		}

		mutated = true;
		engine.removeSystem(removed);
		added = &engine.addSystem<CountingSystem>();
	};

	spk::UpdateContext context{};
	engine.updateState(context);

	ASSERT_NE(added, nullptr);
	EXPECT_EQ(controller.updates, 1u);
	EXPECT_EQ(added->updates, 0u);

	engine.updateState(context);
	EXPECT_EQ(controller.updates, 2u);
	EXPECT_EQ(added->updates, 1u);
}

TEST(CoreEngineTest, ChildTraversalSkipsRemovedAndDefersAddedSiblings)
{
	spk::EngineHeadless engine;
	spk::Entity a("A"), b("B"), added("Added");
	engine.addEntity(&a);
	engine.addEntity(&b);
	const auto *first = engine.root().children().front();
	auto &controller = first == &a ? a : b;
	auto &removed = first == &a ? b : a;
	auto &removedBehaviour = removed.addBehaviour<CountingBehaviour>();
	auto &addedBehaviour = added.addBehaviour<CountingBehaviour>();
	auto &callback = controller.addBehaviour<CallbackBehaviour>();
	bool mutated = false;
	callback.callback = [&]() {
		if (!mutated)
		{
			mutated = true;
			engine.removeEntity(&removed);
			engine.addEntity(&added);
		}
	};
	spk::UpdateContext context{};
	engine.updateState(context);
	EXPECT_EQ(removedBehaviour.updates, 0u);
	EXPECT_EQ(addedBehaviour.updates, 0u);
	engine.updateState(context);
	EXPECT_EQ(removedBehaviour.updates, 0u);
	EXPECT_EQ(addedBehaviour.updates, 1u);
}

TEST(CoreEngineTest, GeometryAndContextStillPropagateWithoutGraphics)
{
	spk::EngineHeadless engine;
	spk::Entity parent("Parent");
	spk::Entity child("Child", &parent);
	const spk::Rect2D geometry{
		.anchor = {12, 34},
		.size = {640, 480}};

	engine.addEntity(&parent);
	engine.handleGeometryChange(geometry);

	EXPECT_EQ(engine.geometry(), geometry);
	EXPECT_EQ(parent.geometry(), geometry);
	EXPECT_EQ(child.geometry(), geometry);
	EXPECT_EQ(parent.context(), &engine);
	EXPECT_EQ(child.context(), &engine);

	engine.removeEntity(&parent);
	EXPECT_EQ(parent.context(), nullptr);
	EXPECT_EQ(child.context(), nullptr);
}

TEST(CoreEngineTest, PolymorphicDestructionReleasesDerivedEngine)
{
	static_assert(std::has_virtual_destructor_v<spk::EngineHeadless>);
	bool derivedDestroyed = false;
	struct DerivedEngine : spk::EngineHeadless
	{
		bool &destroyed;
		explicit DerivedEngine(bool &flag) :
			destroyed(flag)
		{
		}
		~DerivedEngine() override
		{
			destroyed = true;
		}
	};
	std::unique_ptr<spk::EngineHeadless> engine = std::make_unique<DerivedEngine>(derivedDestroyed);
	engine.reset();
	EXPECT_TRUE(derivedDestroyed);
}
