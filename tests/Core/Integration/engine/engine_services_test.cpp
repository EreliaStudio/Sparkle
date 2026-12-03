#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>

#include "collision/box_collider.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "system/services.hpp"

TEST(EngineServicesTest, GlobalWorkerPoolIsSharedAcrossContexts)
{
	spk::EngineHeadless first, second;
	const auto global = spk::services(nullptr);
	const auto a = spk::services(&first);
	const auto b = spk::services(&second);
	EXPECT_EQ(global, spk::services());
	EXPECT_TRUE(global->colliders.expired());
	EXPECT_TRUE(global->raycast.expired());
	EXPECT_TRUE(global->shapeCast.expired());
	EXPECT_EQ(a, spk::services(&first));
	EXPECT_NE(a, b);
	EXPECT_EQ(&global->workerPool(), &a->workerPool());
	EXPECT_EQ(&a->workerPool(), &b->workerPool());
	EXPECT_EQ(&global->workerPool(), &spk::Services::workerPool());
}

TEST(EngineServicesTest, SpatialQueriesAreIsolatedAndExpire)
{
	spk::EngineHeadless second;
	auto first = std::make_unique<spk::EngineHeadless>();
	const auto a = spk::services(first.get());
	const auto b = spk::services(&second);
	auto colliders = a->colliders.lock();
	auto raycast = a->raycast.lock();
	auto shapeCast = a->shapeCast.lock();
	ASSERT_TRUE(colliders);
	ASSERT_TRUE(raycast);
	ASSERT_TRUE(shapeCast);
	EXPECT_NE(raycast, b->raycast.lock());
	EXPECT_NE(shapeCast, b->shapeCast.lock());
	spk::Entity3D target("target");
	auto &collider = target.addComponent<spk::BoxCollider>();
	target.transform().place({5, 0, 0});
	first->addEntity(&target);
	const spk::Geometry::Ray ray{{0, 0, 0}, {1, 0, 0}, 10};
	const spk::CollisionGeometry::Sphere sphere{};
	const auto identity = spk::Matrix4x4::identity();
	EXPECT_EQ(colliders->count(), 1u);
	EXPECT_EQ(b->colliders.lock()->count(), 0u);
	EXPECT_TRUE(raycast->any(ray));
	EXPECT_FALSE(b->raycast.lock()->any(ray));
	EXPECT_EQ(shapeCast->any(sphere, identity, {10, 0, 0}), spk::ShapeCastAnyResult::Hit);
	EXPECT_EQ(b->shapeCast.lock()->any(sphere, identity, {10, 0, 0}), spk::ShapeCastAnyResult::Miss);
	EXPECT_THROW(static_cast<void>(b->shapeCast.lock()->cast(collider, {1, 0, 0})), std::invalid_argument);
	first.reset();
	EXPECT_THROW(static_cast<void>(colliders->count()), std::logic_error);
	colliders.reset();
	EXPECT_TRUE(a->colliders.expired());
	EXPECT_THROW(static_cast<void>(raycast->cast(ray)), std::logic_error);
	EXPECT_THROW(static_cast<void>(shapeCast->cast(sphere, identity, {10, 0, 0})), std::logic_error);
	raycast.reset();
	shapeCast.reset();
	EXPECT_TRUE(a->raycast.expired());
	EXPECT_TRUE(a->shapeCast.expired());
	EXPECT_EQ(&a->workerPool(), &b->workerPool());
}
