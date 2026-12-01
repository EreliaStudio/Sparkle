#include <gtest/gtest.h>

#include <memory>

#include "collision/collision_system.hpp"
#include "collision/sphere_collider.hpp"
#include "collision/trigger_tracker.hpp"
#include "engine/engine_headless.hpp"
#include "engine/entity3d.hpp"

namespace
{
	class CoverageSource final : public spk::CollisionSystem::CoverageSource
	{
	private:
		class Snapshot final : public spk::CollisionSystem::Coverage
		{
		private:
			bool _available;

		public:
			explicit Snapshot(bool available) :
				_available(available)
			{
			}

			bool coversRay(const spk::Geometry::Ray &) const override
			{
				return _available;
			}

			bool coversRegion(const spk::CollisionSystem::Region &) const override
			{
				return _available;
			}
		};

	public:
		bool available = false;

		CoverageSource() :
			spk::CollisionSystem::CoverageSource("Test coverage")
		{
		}

		std::shared_ptr<const spk::CollisionSystem::Coverage> captureCoverage() const override
		{
			return std::make_shared<const Snapshot>(available);
		}
	};
}

TEST(CollisionCoverageTest, UnknownCoverageIsNotAConfirmedMissAndOldViewsRetainFacts)
{
	spk::EngineHeadless engine;
	auto &source = engine.addSystem<CoverageSource>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto old = collision.capture();
	const spk::Geometry::Ray ray({}, {1, 0, 0}, 3);
	EXPECT_EQ(old.raycast(ray).status, spk::CollisionSystem::Status::IncompleteCoverage);
	EXPECT_FALSE(old.raycast(ray).coverageComplete);
	EXPECT_FALSE(old.raycastAll(ray).coverageComplete);
	EXPECT_FALSE(old.raycastAny(ray).coverageComplete);
	EXPECT_FALSE(old.overlap(spk::Geometry::Sphere{{}, 1}).coverageComplete);
	source.available = true;
	const auto current = collision.capture();
	EXPECT_EQ(current.raycast(ray).status, spk::CollisionSystem::Status::Complete);
	EXPECT_TRUE(current.raycast(ray).coverageComplete);
	EXPECT_FALSE(current.raycast(ray).hit);
	EXPECT_FALSE(old.raycast(ray).coverageComplete);
}

TEST(CollisionCoverageTest, KnownHitIsRetainedButCoverageRemainsIncomplete)
{
	spk::EngineHeadless engine;
	(void)engine.addSystem<CoverageSource>();
	spk::Entity3D actor("Actor");
	engine.addEntity(&actor);
	(void)actor.addBehaviour<spk::SphereCollider>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto result = collision.capture().raycastAny(spk::Geometry::Ray({-2, 0, 0}, {1, 0, 0}, 4));
	EXPECT_TRUE(result.hit);
	EXPECT_EQ(result.status, spk::CollisionSystem::Status::IncompleteCoverage);
	EXPECT_FALSE(result.coverageComplete);
}

TEST(CollisionCoverageTest, IncompleteTriggerSampleDoesNotInventExit)
{
	spk::EngineHeadless engine;
	auto &source = engine.addSystem<CoverageSource>();
	source.available = true;
	spk::Entity3D actor("Actor");
	spk::Entity3D sensor("Sensor");
	engine.addEntity(&actor);
	engine.addEntity(&sensor);
	auto &body = actor.addBehaviour<spk::SphereCollider>();
	auto &trigger = sensor.addBehaviour<spk::SphereCollider>();
	trigger.setMode(spk::Collider::Mode::Trigger);
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const auto first = collision.capture();
	const auto key = collision.key(body);
	ASSERT_TRUE(key);
	spk::TriggerTracker tracker;
	ASSERT_EQ(tracker.sample(first, *key).eventContainer.size(), 1u);
	source.available = false;
	sensor.removeBehaviour(trigger);
	const auto partial = tracker.sample(collision.capture(), *key);
	EXPECT_EQ(partial.status, spk::CollisionSystem::Status::IncompleteCoverage);
	EXPECT_TRUE(partial.eventContainer.empty());
	source.available = true;
	const auto complete = tracker.sample(collision.capture(), *key);
	ASSERT_EQ(complete.eventContainer.size(), 1u);
	EXPECT_EQ(complete.eventContainer.front().transition, spk::TriggerTracker::Transition::Exit);
}

TEST(CollisionCoverageTest, LineOfSightDistinguishesClearBlockedAndUnknown)
{
	using Visibility = spk::CollisionSystem::Visibility;
	spk::EngineHeadless engine;
	auto &source = engine.addSystem<CoverageSource>();
	spk::Entity3D actor("Actor");
	engine.addEntity(&actor);
	auto &body = actor.addBehaviour<spk::SphereCollider>();
	auto &collision = engine.addSystem<spk::CollisionSystem>();
	const spk::Geometry::Segment segment{{-2, 0, 0}, {2, 0, 0}};
	const auto blocked = collision.capture().lineOfSight(segment);
	EXPECT_EQ(blocked.visibility, Visibility::Blocked);
	EXPECT_FALSE(blocked.query.coverageComplete);
	body.setMode(spk::Collider::Mode::Trigger);
	EXPECT_EQ(collision.capture().lineOfSight(segment).visibility, Visibility::Unknown);
	source.available = true;
	const auto clear = collision.capture();
	EXPECT_EQ(clear.lineOfSight(segment).visibility, Visibility::Clear);
	EXPECT_EQ(clear.lineOfSight(segment, {}).visibility, Visibility::Blocked);
	body.setMode(spk::Collider::Mode::Solid);
	const auto solid = collision.capture();
	spk::CollisionSystem::Filter filter;
	filter.ignoredCollider = collision.key(body);
	EXPECT_EQ(solid.lineOfSight(segment, filter).visibility, Visibility::Clear);
	EXPECT_EQ(solid.lineOfSight({{-2, 0, 0}, {-1, 0, 0}}).visibility, Visibility::Clear);
}
