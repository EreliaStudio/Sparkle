#include <gtest/gtest.h>

#include "collision/sphere_collider.hpp"
#include "collision/trigger_tracker.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"
#include "engine/transform3d.hpp"

TEST(TriggerTrackerTest, EnterStayExitAndRemovalUseCommittedViews)
{
	using Transition = spk::TriggerTracker::Transition;
	spk::EngineHeadless engine;
	spk::Entity3D actor("Actor");
	spk::Entity3D sensor("Sensor");
	engine.addEntity(&actor);
	engine.addEntity(&sensor);
	auto &body = actor.addComponent<spk::SphereCollider>();
	auto &trigger = sensor.addComponent<spk::SphereCollider>();
	trigger.setMode(spk::Collider::Mode::Trigger);
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto initial = collision.capture();
	const auto bodyKey = collision.key(body);
	const auto triggerKey = collision.key(trigger);
	ASSERT_TRUE(bodyKey);
	ASSERT_TRUE(triggerKey);
	spk::TriggerTracker tracker;
	const auto enter = tracker.sample(initial, *bodyKey);
	ASSERT_EQ(enter.eventContainer.size(), 1u);
	EXPECT_EQ(enter.eventContainer.front().trigger, *triggerKey);
	EXPECT_EQ(enter.eventContainer.front().transition, Transition::Enter);
	EXPECT_EQ(tracker.sample(initial, *bodyKey).status, spk::CollisionSystem::Status::Indeterminate);
	const auto stay = tracker.sample(collision.capture(), *bodyKey);
	ASSERT_EQ(stay.eventContainer.size(), 1u);
	EXPECT_EQ(stay.eventContainer.front().transition, Transition::Stay);
	sensor.transform().place({10, 0, 0});
	const auto exit = tracker.sample(collision.capture(), *bodyKey);
	ASSERT_EQ(exit.eventContainer.size(), 1u);
	EXPECT_EQ(exit.eventContainer.front().transition, Transition::Exit);
	EXPECT_TRUE(tracker.sample(collision.capture(), *bodyKey).eventContainer.empty());
	sensor.transform().place({0, 0, 0});
	ASSERT_EQ(tracker.sample(collision.capture(), *bodyKey).eventContainer.size(), 1u);
	sensor.removeComponent(trigger);
	const auto removed = tracker.sample(collision.capture(), *bodyKey);
	ASSERT_EQ(removed.eventContainer.size(), 1u);
	EXPECT_EQ(removed.eventContainer.front().transition, Transition::Exit);
	EXPECT_EQ(removed.eventContainer.front().trigger, *triggerKey);
}
