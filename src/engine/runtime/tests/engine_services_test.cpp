#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "../../../../tests/common/collision/mesh_fixtures.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs3d/entity3d.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"
#include "core/threading/worker_pool.hpp"

static_assert(std::is_same_v<decltype(spk::services()), spk::Services>);
static_assert(std::is_copy_constructible_v<spk::Services>);
static_assert(std::is_copy_assignable_v<spk::Services>);
static_assert(std::is_same_v<decltype(std::declval<const spk::Services &>()->shapeCast), spk::ShapeCastService *>);
static_assert(!std::is_assignable_v<decltype((std::declval<const spk::Services &>()->shapeCast)), spk::ShapeCastService *>);

TEST(EngineServicesTest, GlobalWorkerPoolIsSharedAcrossContexts)
{
	spk::Simulation first, second;
	const auto global = spk::services(nullptr);
	const auto a = spk::services(&first);
	const auto b = spk::services(&second);
	EXPECT_EQ(global, spk::services());
	EXPECT_EQ(global, spk::Services{});
	EXPECT_TRUE(global->colliders == nullptr);
	EXPECT_TRUE(global->raycast == nullptr);
	EXPECT_TRUE(global->shapeCast == nullptr);
	EXPECT_EQ(a, spk::services(&first));
	const spk::Simulation &readOnly = first;
	EXPECT_EQ(a, spk::services(&readOnly));
	EXPECT_NE(a, b);
	EXPECT_EQ(&global->workerPool(), &a->workerPool());
	EXPECT_EQ(&a->workerPool(), &b->workerPool());
	EXPECT_EQ(&global->workerPool(), &spk::Services::workerPool());
}

TEST(EngineServicesTest, SpatialQueriesAreIsolated)
{
	spk::Simulation second;
	auto first = std::make_unique<spk::Simulation>();
	const auto a = spk::services(first.get());
	const auto b = spk::services(&second);
	const spk::Services copy = a;
	spk::Services assigned;
	assigned = copy;
	EXPECT_EQ(a, copy);
	EXPECT_EQ(a, assigned);
	EXPECT_EQ(copy->shapeCast, a->shapeCast);
	auto colliders = a->colliders;
	auto raycast = a->raycast;
	auto shapeCast = a->shapeCast;
	ASSERT_TRUE(colliders);
	ASSERT_TRUE(raycast);
	ASSERT_TRUE(shapeCast);
	EXPECT_NE(raycast, b->raycast);
	EXPECT_NE(shapeCast, b->shapeCast);
	spk::Entity3D target("target");
	auto &collider = sparkle_test::collision::addMesh(target, sparkle_test::collision::Box{});
	target.transform().place({5, 0, 0});
	first->addEntity(&target);
	const spk::Geometry::Ray ray{{0, 0, 0}, {1, 0, 0}, 10};
	const sparkle_test::collision::Sphere sphere{};
	const auto identity = spk::Matrix4x4::identity();
	EXPECT_EQ(colliders->count(), 1u);
	EXPECT_EQ(b->colliders->count(), 0u);
	EXPECT_TRUE(raycast->any(ray));
	EXPECT_FALSE(b->raycast->any(ray));
	EXPECT_EQ(shapeCast->any(sphere, identity, {10, 0, 0}), spk::ShapeCastAnyResult::Hit);
	EXPECT_EQ(b->shapeCast->any(sphere, identity, {10, 0, 0}), spk::ShapeCastAnyResult::Miss);
	EXPECT_THROW(static_cast<void>(b->shapeCast->cast(collider, {1, 0, 0})), std::invalid_argument);
	first.reset();
	EXPECT_EQ(a->colliders, nullptr);
	EXPECT_EQ(a->raycast, nullptr);
	EXPECT_EQ(a->shapeCast, nullptr);
	EXPECT_EQ(copy->colliders, nullptr);
	EXPECT_EQ(copy->raycast, nullptr);
	EXPECT_EQ(copy->shapeCast, nullptr);
	EXPECT_EQ(assigned->colliders, nullptr);
	EXPECT_EQ(assigned->raycast, nullptr);
	EXPECT_EQ(assigned->shapeCast, nullptr);
	EXPECT_EQ(&a->workerPool(), &b->workerPool());
	EXPECT_EQ(b, spk::services(&second));
	EXPECT_EQ(b->colliders->count(), 0u);
	EXPECT_FALSE(b->raycast->any(ray));
	EXPECT_EQ(&spk::services()->workerPool(), &b->workerPool());
}

TEST(EngineServicesTest, ReconstructingEngineAtSameAddressStartsWithEmptyIndex)
{
	alignas(spk::Simulation) std::byte storage[sizeof(spk::Simulation)];
	auto *first = std::construct_at(reinterpret_cast<spk::Simulation *>(storage));
	spk::Entity3D target("target");
	sparkle_test::collision::addMesh(target, sparkle_test::collision::Box{});
	first->addEntity(&target);
	const auto old = spk::services(first);
	EXPECT_EQ(old->colliders->count(), 1u);
	std::destroy_at(first);
	EXPECT_EQ(old->colliders, nullptr);
	EXPECT_EQ(old->raycast, nullptr);
	EXPECT_EQ(old->shapeCast, nullptr);
	auto *second = std::construct_at(reinterpret_cast<spk::Simulation *>(storage));
	const auto current = spk::services(second);
	EXPECT_NE(old, current);
	EXPECT_EQ(old->colliders, nullptr);
	EXPECT_EQ(old->raycast, nullptr);
	EXPECT_EQ(old->shapeCast, nullptr);
	EXPECT_EQ(current->colliders->count(), 0u);
	EXPECT_NE(current->raycast, nullptr);
	EXPECT_NE(current->shapeCast, nullptr);
	std::destroy_at(second);
	EXPECT_EQ(current->colliders, nullptr);
	EXPECT_EQ(current->raycast, nullptr);
	EXPECT_EQ(current->shapeCast, nullptr);
}
