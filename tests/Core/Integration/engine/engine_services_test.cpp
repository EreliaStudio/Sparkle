#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "system/services.hpp"

static_assert(std::is_same_v<decltype(spk::services()), spk::Services>);
static_assert(std::is_copy_constructible_v<spk::Services>);
static_assert(std::is_copy_assignable_v<spk::Services>);

TEST(EngineServicesTest, GlobalWorkerPoolIsSharedAcrossContexts)
{
	spk::EngineHeadless first, second;
	const auto global = spk::services(nullptr);
	const auto a = spk::services(&first);
	const auto b = spk::services(&second);
	EXPECT_EQ(global, spk::services());
	EXPECT_EQ(global, spk::Services{});
	EXPECT_EQ(a, spk::services(&first));
	const spk::EngineHeadless &readOnly = first;
	EXPECT_EQ(a, spk::services(&readOnly));
	EXPECT_NE(a, b);
	EXPECT_EQ(&global->workerPool(), &a->workerPool());
	EXPECT_EQ(&a->workerPool(), &b->workerPool());
	EXPECT_EQ(&global->workerPool(), &spk::Services::workerPool());
}

TEST(EngineServicesTest, CopiesSurviveEngineDestruction)
{
	auto engine = std::make_unique<spk::EngineHeadless>();
	const auto original = spk::services(engine.get());
	const auto copy = original;
	spk::Services assigned;
	assigned = copy;
	engine.reset();
	EXPECT_EQ(original, copy);
	EXPECT_EQ(copy, assigned);
	EXPECT_EQ(&copy->workerPool(), &spk::services()->workerPool());
}

TEST(EngineServicesTest, ReconstructedEngineHasDistinctServiceIdentity)
{
	alignas(spk::EngineHeadless) std::byte storage[sizeof(spk::EngineHeadless)];
	auto *first = std::construct_at(reinterpret_cast<spk::EngineHeadless *>(storage));
	const auto old = spk::services(first);
	std::destroy_at(first);
	auto *second = std::construct_at(reinterpret_cast<spk::EngineHeadless *>(storage));
	const auto current = spk::services(second);
	EXPECT_NE(old, current);
	std::destroy_at(second);
	EXPECT_EQ(&old->workerPool(), &current->workerPool());
}
