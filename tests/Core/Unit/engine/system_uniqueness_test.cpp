#include <gtest/gtest.h>

#include <stdexcept>

#include "engine/engine_headless.hpp"

namespace
{
	class TestSystem : public spk::System
	{
	public:
		using System::System;
	};

	class DerivedTestSystem final : public TestSystem
	{
	public:
		using TestSystem::TestSystem;
	};

	class CountingSystem final : public spk::System
	{
	public:
		explicit CountingSystem(int &constructions)
		{
			++constructions;
		}
	};
}

TEST(SystemUniquenessTest, DuplicateRejectedBeforeConstruction)
{
	spk::EngineHeadless engine;
	int constructions = 0;
	auto &first = engine.addSystem<CountingSystem>(constructions);
	EXPECT_THROW(engine.addSystem<CountingSystem>(constructions), std::logic_error);
	EXPECT_EQ(constructions, 1);
	EXPECT_EQ(engine.getSystem<CountingSystem>(), &first);
	EXPECT_EQ(engine.getSystems<CountingSystem>().size(), 1u);
}

TEST(SystemUniquenessTest, NameDoesNotAffectUniqueness)
{
	spk::EngineHeadless engine;
	engine.addSystem<TestSystem>("first");
	EXPECT_THROW(engine.addSystem<TestSystem>("second"), std::logic_error);
	EXPECT_EQ(engine.getSystems<TestSystem>().size(), 1u);
}

TEST(SystemUniquenessTest, IndependentEnginesMayUseSameType)
{
	spk::EngineHeadless first;
	spk::EngineHeadless second;
	auto &a = first.addSystem<TestSystem>();
	auto &b = second.addSystem<TestSystem>();
	EXPECT_NE(&a, &b);
	EXPECT_EQ(a.engine(), &first);
	EXPECT_EQ(b.engine(), &second);
}

TEST(SystemUniquenessTest, DistinctConcreteTypesMayCoexist)
{
	spk::EngineHeadless engine;
	engine.addSystem<TestSystem>();
	engine.addSystem<DerivedTestSystem>();
	EXPECT_EQ(engine.getSystems<TestSystem>().size(), 2u);
	EXPECT_EQ(engine.getSystems<DerivedTestSystem>().size(), 1u);
	EXPECT_THROW(engine.addSystem<DerivedTestSystem>(), std::logic_error);
}

TEST(SystemUniquenessTest, RemovalAllowsRecreation)
{
	spk::EngineHeadless engine;
	auto &first = engine.addSystem<TestSystem>();
	engine.removeSystem(first);
	EXPECT_EQ(engine.getSystem<TestSystem>(), nullptr);
	EXPECT_NO_THROW(engine.addSystem<TestSystem>());
	EXPECT_EQ(engine.getSystems<TestSystem>().size(), 1u);
}
