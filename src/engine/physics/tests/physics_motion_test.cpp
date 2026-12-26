#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <numbers>
#include <random>
#include <stdexcept>
#include <tuple>
#include <vector>

#include "../../../../tests/common/collision/mesh_fixtures.hpp"
#include "core/runtime/update_context.hpp"
#include "engine/collision/mesh_intersection.hpp"
#include "engine/collision/spatial_query_services.hpp"
#include "engine/ecs/services.hpp"
#include "engine/ecs/simulation.hpp"
#include "engine/ecs3d/transform3d.hpp"
#include "engine/physics/physics_component3d.hpp"
#include "engine/physics/physics_system3d.hpp"

namespace
{
	using namespace spk;

	void step(Simulation &engine)
	{
		UpdateContext context{std::chrono::seconds(1), std::chrono::seconds(1)};
		engine.updateState(context);
	}

	double firstBarContactAngle(const Entity3D &bar, const Entity3D &obstacle)
	{
		const auto &source = bar.getComponent<MeshCollider>()->mesh();
		const auto &target = obstacle.getComponent<MeshCollider>()->mesh();
		const auto intersects = [&](float angle) {
			return Geometry::intersects(source, Matrix4x4::rotation(0, 0, angle), target, obstacle.transform().modelMatrix());
		};
		float low = 0, high = 90;
		EXPECT_FALSE(intersects(low));
		EXPECT_TRUE(intersects(high));
		for (int iteration = 0; iteration < 22; ++iteration)
		{
			const auto middle = (low + high) / 2;
			if (intersects(middle))
			{
				high = middle;
			}
			else
			{
				low = middle;
			}
		}
		return high;
	}

	TEST(PhysicsMotionIntegrationTest, GravityIsOptInAndAcceleratesStationaryBody)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		system.setGravityForce({0, -10, 0});
		Entity3D falling("falling"), floating("floating");
		auto &physics = falling.addComponent<PhysicsComponent3D>();
		auto &other = floating.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		engine.addEntity(&falling);
		engine.addEntity(&floating);
		step(engine);
		EXPECT_EQ(physics.velocity(), Vector3(0, -10, 0));
		EXPECT_EQ(falling.transform().position(), Vector3(0, -10, 0));
		EXPECT_EQ(other.velocity(), Vector3{});
		EXPECT_EQ(floating.transform().position(), Vector3{});
		step(engine);
		EXPECT_EQ(physics.velocity(), Vector3(0, -20, 0));
		EXPECT_EQ(falling.transform().position(), Vector3(0, -30, 0));
	}

	TEST(PhysicsMotionIntegrationTest, GravityLandingAndSupportRemoval)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		system.setGravityForce({0, -10, 0});
		Entity3D falling("falling"), ground("ground");
		sparkle_test::collision::addPhysicalMesh(falling, sparkle_test::collision::Box{});
		auto &support = sparkle_test::collision::addPhysicalMesh(ground, sparkle_test::collision::Box{{}, {10, 1, 10}});
		falling.transform().place({0, 2, 0});
		auto &physics = falling.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		engine.addEntity(&falling);
		engine.addEntity(&ground);
		int entered = 0, exited = 0;
		auto entry = physics.grounded().OnGrounded().subscribe([&](const Collider *collider) {
			EXPECT_EQ(collider, &support);
			++entered;
		});
		auto exit = physics.grounded().OnUngrounded().subscribe([&](const Collider *) {
			++exited;
		});
		step(engine);
		EXPECT_TRUE(physics.isGrounded());
		EXPECT_EQ(physics.grounded().support(), &support);
		EXPECT_NEAR(falling.transform().position().y, 1, 1e-4);
		EXPECT_NEAR(physics.velocity().y, 0, 1e-5);
		step(engine);
		EXPECT_EQ(entered, 1);
		ground.transform().place({100, 0, 0});
		step(engine);
		EXPECT_FALSE(physics.isGrounded());
		EXPECT_EQ(exited, 1);
		EXPECT_LT(falling.transform().position().y, 1);
	}

	TEST(PhysicsMotionIntegrationTest, GroundingObserversSeeCoherentSupportStateAndReverseLinks)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), ground("ground");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{});
		auto &support = sparkle_test::collision::addPhysicalMesh(ground, sparkle_test::collision::Box{{}, {10, 1, 10}});
		body.transform().place({0, 1, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		engine.addEntity(&body);
		engine.addEntity(&ground);
		bool enteredCoherent = false;
		bool exitedCoherent = false;
		int entries = 0;
		int exits = 0;
		auto entry = physics.grounded().OnGrounded().subscribe([&](const Collider *collider) {
			++entries;
			enteredCoherent = collider == &support && physics.isGrounded() &&
							  physics.grounded().support() == &support &&
							  physics.grounded().normal().y > 0.0f &&
							  support.supportedObjects().contains(&physics);
		});
		auto exit = physics.grounded().OnUngrounded().subscribe([&](const Collider *collider) {
			++exits;
			exitedCoherent = collider == &support && !physics.isGrounded() &&
							 physics.grounded().support() == nullptr &&
							 !support.supportedObjects().contains(&physics);
		});
		step(engine);
		ASSERT_TRUE(physics.isGrounded());
		EXPECT_EQ(entries, 1);
		EXPECT_EQ(exits, 0);
		EXPECT_TRUE(enteredCoherent);
		EXPECT_FALSE(exitedCoherent);
		ground.transform().place({100, 0, 0});
		step(engine);
		EXPECT_FALSE(physics.isGrounded());
		EXPECT_EQ(entries, 1);
		EXPECT_EQ(exits, 1);
		EXPECT_TRUE(enteredCoherent);
		EXPECT_TRUE(exitedCoherent);
	}

	TEST(PhysicsMotionIntegrationTest, StepsUpAndDownWithoutAddingVerticalVelocity)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), ground("ground"), stepMesh("step");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{{}, {0.5f, 1, 0.5f}});
		sparkle_test::collision::addPhysicalMesh(ground, sparkle_test::collision::Box{{}, {20, 1, 20}});
		sparkle_test::collision::addPhysicalMesh(stepMesh, sparkle_test::collision::Box{{}, {2, 0.25f, 2}});
		stepMesh.transform().place({1, 0.625f, 0});
		body.transform().place({-1, 1, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(0.35f);
		engine.addEntity(&body);
		engine.addEntity(&ground);
		engine.addEntity(&stepMesh);
		step(engine);
		ASSERT_TRUE(physics.isGrounded());
		physics.setVelocity({2, 0, 0});
		step(engine);
		EXPECT_NEAR(body.transform().position().x, 1, 1e-4);
		EXPECT_NEAR(body.transform().position().y, 1.25, 1e-4);
		EXPECT_EQ(physics.velocity(), Vector3(2, 0, 0));
		EXPECT_TRUE(physics.isGrounded());
		step(engine);
		EXPECT_NEAR(body.transform().position().x, 3, 1e-4);
		EXPECT_NEAR(body.transform().position().y, 1, 1e-4);
		EXPECT_TRUE(physics.isGrounded());
	}

	// Rotate the full fixture around world up, including the faceted capsule.
	// The inverse analytic rotation keeps the existing local-space oracles
	// independent of the physics solver and its world-space contact normals.
	Vector3 yawVector(const Vector3 &value, float degrees)
	{
		const float radians = degrees * std::numbers::pi_v<float> / 180;
		const float cosine = std::cos(radians);
		const float sine = std::sin(radians);
		return {cosine * value.x + sine * value.z, value.y, -sine * value.x + cosine * value.z};
	}

	void yawFixture(Entity3D &entity, float degrees)
	{
		if (degrees != 0)
		{
			auto &transform = entity.transform();
			transform.setPose(yawVector(transform.position(), degrees), Quaternion::fromEuler({0, degrees, 0}) * transform.rotation());
		}
	}

	void capsuleStairTicks(bool descending, bool diagonal, float rise, float yaw = 0)
	{
		SCOPED_TRACE(yaw);
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D body("capsule"), floor("floor"), platform("platform");
		constexpr float radius = 0.35f;
		constexpr float halfSegment = 0.45f;
		constexpr float halfHeight = radius + halfSegment;
		constexpr float run = 0.8f;
		constexpr int count = 5;
		constexpr float stepLimit = 0.35f;
		constexpr auto delta = std::chrono::milliseconds(20);
		auto &collider = body.addComponent<MeshCollider>();
		collider.bind(Geometry::Primitives::capsule({}, radius, halfSegment));
		collider.setGroups({"Physics"});
		sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {24, 0.5f, 16}});
		floor.transform().place({0, -0.25f, 0});
		yawFixture(floor, yaw);
		engine.addEntity(&floor);
		std::vector<std::unique_ptr<Entity3D>> stairs;
		for (int i = 0; i < count; ++i)
		{
			const float height = rise * (i + 1);
			auto stair = std::make_unique<Entity3D>("stair");
			sparkle_test::collision::addPhysicalMesh(*stair, sparkle_test::collision::Box{{}, {run, height, 5}});
			stair->transform().place({run * (i + 0.5f), height / 2, 0});
			yawFixture(*stair, yaw);
			engine.addEntity(stair.get());
			stairs.push_back(std::move(stair));
		}
		sparkle_test::collision::addPhysicalMesh(platform, sparkle_test::collision::Box{{}, {6, rise * count, 5}});
		platform.transform().place({run * count + 3, rise * count / 2, 0});
		yawFixture(platform, yaw);
		engine.addEntity(&platform);
		body.transform().place(descending ? Vector3{5.5f, rise * count + halfHeight, 0} : Vector3{-1.5f, halfHeight, diagonal ? -1.5f : 0.0f});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(stepLimit);
		yawFixture(body, yaw);
		engine.addEntity(&body);
		std::size_t accepted = 0;
		float highest = body.transform().position().y;
		for (int tick = 0; tick < 200; ++tick)
		{
			const Vector3 direction = tick >= 10 && tick < 165 ? Vector3{descending ? -2.8f : 2.8f, 0, diagonal ? 0.65f : 0.0f} : Vector3{};
			const auto previous = body.transform().position();
			auto velocity = direction;
			velocity.y = physics.isGrounded() ? 0 : physics.velocity().y;
			physics.setVelocity(yawVector(velocity, yaw));
			UpdateContext context{delta * (tick + 1), delta};
			engine.updateState(context);
			const auto position = body.transform().position();
			highest = (std::max)(highest, position.y);
			accepted += system.statistics().acceptedSteps;
			EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
			EXPECT_LE(position.y - previous.y, stepLimit + 1e-3f) << tick;
			if (tick >= 10)
			{
				EXPECT_TRUE(physics.isGrounded()) << tick << " position=" << position << " previous=" << previous << " velocity=" << physics.velocity() << " acceptedSteps=" << system.statistics().acceptedSteps;
				EXPECT_GE(position.y - previous.y, -stepLimit - 1e-3f) << tick;
			}
			const Vector3 displacement{position.x - previous.x, 0, position.z - previous.z};
			EXPECT_LE(displacement.length(), direction.length() * 0.02 + 1e-3) << tick;
		}
		const auto end = yawVector(body.transform().position(), -yaw);
		EXPECT_TRUE(physics.isGrounded());
		if (descending)
		{
			EXPECT_LT(end.x, -0.5f);
			EXPECT_NEAR(end.y, halfHeight, 2e-3);
		}
		else if (rise > stepLimit)
		{
			EXPECT_LT(end.x, 0.1f);
			EXPECT_NEAR(highest, halfHeight, 2e-3);
			EXPECT_EQ(accepted, 0u);
		}
		else
		{
			EXPECT_GT(end.x, 4.5f);
			EXPECT_NEAR(end.y, count * rise + halfHeight, 2e-3);
			EXPECT_LE(highest, count * rise + halfHeight + 2e-3f);
			EXPECT_GT(accepted, 0u);
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsStairsAtFiftyHertz)
	{
		capsuleStairTicks(false, false, 0.25f);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleDescendsStairsAtFiftyHertz)
	{
		capsuleStairTicks(true, false, 0.25f);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsDiagonalStairsAtFiftyHertz)
	{
		capsuleStairTicks(false, true, 0.25f);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleCannotRatchetUpOversizedStep)
	{
		capsuleStairTicks(false, false, 0.4f);
	}

	TEST(PhysicsMotionIntegrationTest, StairCrossesTriggerAlongCommittedVerticalSegment)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), floor("floor"), obstacle("step"), zone("trigger");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{{}, {0.5f, 1, 0.5f}});
		sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {10, 1, 10}});
		sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Box{{}, {2, 0.25f, 2}});
		obstacle.transform().place({1, 0.625f, 0});
		auto &trigger = sparkle_test::collision::addMesh(zone, sparkle_test::collision::Box{{}, {0.15f, 0.1f, 0.2f}});
		trigger.setIsTrigger(true);
		zone.transform().place({-0.25f, 1.8f, 0});
		body.transform().place({-1, 1, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(0.4f);
		engine.addEntity(&floor);
		engine.addEntity(&obstacle);
		engine.addEntity(&zone);
		engine.addEntity(&body);
		int entered = 0, exited = 0;
		auto entry = trigger.OnEntry().subscribe([&](const CollisionHit &) {
			++entered;
		});
		auto exit = trigger.OnExit().subscribe([&](const CollisionHit &) {
			++exited;
		});
		step(engine);
		ASSERT_TRUE(physics.isGrounded());
		physics.setVelocity({2, 0, 0});
		step(engine);
		EXPECT_NEAR(body.transform().position().x, 1, 1e-4);
		EXPECT_EQ(entered, 1);
		EXPECT_EQ(exited, 1);
		EXPECT_EQ(trigger.contactCount(), 0u);
	}

	TEST(PhysicsMotionIntegrationTest, GroundSupportSurvivesAdjacentColliderUntilRemoved)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), left("left"), right("right");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{});
		auto &a = sparkle_test::collision::addPhysicalMesh(left, sparkle_test::collision::Box{{}, {4, 1, 4}});
		auto &b = sparkle_test::collision::addPhysicalMesh(right, sparkle_test::collision::Box{{}, {4, 1, 4}});
		left.transform().place({-2, 0, 0});
		right.transform().place({2, 0, 0});
		body.transform().place({0, 1, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		engine.addEntity(&left);
		engine.addEntity(&right);
		engine.addEntity(&body);
		step(engine);
		ASSERT_TRUE(physics.isGrounded());
		const auto *first = physics.grounded().support();
		ASSERT_TRUE(first == &a || first == &b);
		EXPECT_TRUE(first->supportedObjects().contains(&physics));
		int exited = 0, entered = 0;
		auto exit = physics.grounded().OnUngrounded().subscribe([&](const Collider *) {
			++exited;
		});
		auto entry = physics.grounded().OnGrounded().subscribe([&](const Collider *) {
			++entered;
		});
		step(engine);
		EXPECT_EQ(physics.grounded().support(), first);
		if (first == &a)
		{
			a.unbind();
		}
		else
		{
			b.unbind();
		}
		step(engine);
		EXPECT_TRUE(physics.isGrounded());
		EXPECT_EQ(physics.grounded().support(), first == &a ? &b : &a);
		EXPECT_EQ(entered, 1);
		EXPECT_EQ(exited, 1);
		EXPECT_TRUE(first->supportedObjects().empty());
		EXPECT_NEAR(body.transform().position().y, 1, 1e-4);
	}

	TEST(PhysicsMotionIntegrationTest, JumpLeavesGroundAndLands)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		system.setGravityForce({0, -10, 0});
		Entity3D body("body"), floor("floor");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{});
		sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {10, 1, 10}});
		body.transform().place({0, 1, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(0.35f);
		engine.addEntity(&body);
		engine.addEntity(&floor);
		const auto delta = std::chrono::milliseconds(20);
		const auto tick = [&](int index) {
			UpdateContext context{delta * index, delta};
			engine.updateState(context);
		};
		tick(1);
		ASSERT_TRUE(physics.isGrounded());
		physics.addVelocity({0, 4, 0});
		tick(2);
		EXPECT_FALSE(physics.isGrounded());
		EXPECT_GT(body.transform().position().y, 1);
		for (int i = 3; i <= 80; ++i)
		{
			tick(i);
		}
		EXPECT_TRUE(physics.isGrounded());
		EXPECT_NEAR(body.transform().position().y, 1, 1e-4);
		EXPECT_NEAR(physics.velocity().y, 0, 1e-4);
	}

	TEST(PhysicsMotionIntegrationTest, TallStepAndLowCeilingRejectSpeculativeMotion)
	{
		for (const bool lowCeiling : {false, true})
		{
			Simulation engine;
			engine.addSystem<PhysicsSystem3D>();
			Entity3D body("body"), floor("floor"), obstacle("step"), ceiling("ceiling");
			sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{});
			sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {10, 1, 10}});
			const float height = lowCeiling ? 0.25f : 0.7f;
			sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Box{{}, {2, height, 2}});
			obstacle.transform().place({1, 0.5f + height / 2, 0});
			if (lowCeiling)
			{
				sparkle_test::collision::addPhysicalMesh(ceiling, sparkle_test::collision::Box{{}, {10, 0.2f, 4}});
				ceiling.transform().place({0, 1.7f, 0});
				engine.addEntity(&ceiling);
			}
			body.transform().place({-2, 1, 0});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setStepHeight(0.4f);
			engine.addEntity(&body);
			engine.addEntity(&floor);
			engine.addEntity(&obstacle);
			step(engine);
			ASSERT_TRUE(physics.isGrounded());
			physics.setVelocity({3, 0, 0});
			step(engine);
			EXPECT_NEAR(body.transform().position().x, -0.5f, 1e-4);
			EXPECT_NEAR(body.transform().position().y, 1, 1e-4);
			EXPECT_TRUE(physics.isGrounded());
		}
	}

	TEST(PhysicsMotionIntegrationTest, WalkableRampPreservesSurfaceSpeed)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), ramp("ramp");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{{}, {0.5f, 1, 0.5f}});
		sparkle_test::collision::addPhysicalMesh(ramp, sparkle_test::collision::Box{{}, {8, 0.2f, 4}});
		ramp.transform().rotate({0, 0, 45});
		body.transform().place({-1, 2, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(0.3f);
		engine.addEntity(&body);
		engine.addEntity(&ramp);
		step(engine);
		ASSERT_TRUE(physics.isGrounded()) << "position=" << body.transform().position() << " velocity=" << physics.velocity();
		const auto before = body.transform().position();
		physics.setVelocity({1, 0, 0});
		step(engine);
		const auto moved = body.transform().position() - before;
		EXPECT_NEAR(moved.x, std::sqrt(0.5), 1e-3);
		EXPECT_NEAR(moved.y, std::sqrt(0.5), 1e-3);
		EXPECT_NEAR(physics.velocity().length(), 1, 1e-4);
		EXPECT_TRUE(physics.isGrounded());
	}

	// Independent support-plane oracle: minimum signed distance of the actual
	// faceted mesh vertices, not a collision query or an idealized capsule.
	double minimumPlaneDistance(const Geometry::Mesh &mesh, const Vector3 &position, double normalX, double normalY, double planeOffset = 0)
	{
		double distance = normalX * (position.x + mesh.vertices().front().x) + normalY * (position.y + mesh.vertices().front().y) - planeOffset;
		for (const auto &vertex : mesh.vertices())
		{
			distance = (std::min)(distance, normalX * (position.x + vertex.x) + normalY * (position.y + vertex.y) - planeOffset);
		}
		return distance;
	}

	void capsuleRampTicks(float angle, bool descending = false, bool diagonal = false, float yaw = 0)
	{
		SCOPED_TRACE(yaw);
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("capsule"), floor("floor"), ramp("ramp"), platform("platform");
		constexpr float radius = 0.35f;
		constexpr float halfSegment = 0.45f;
		constexpr float halfHeight = radius + halfSegment;
		constexpr float run = 4;
		constexpr float thickness = 0.2f;
		constexpr auto delta = std::chrono::milliseconds(20);
		const float radians = angle * std::numbers::pi_v<float> / 180;
		const float height = run * std::tan(radians);
		auto &collider = body.addComponent<MeshCollider>();
		collider.bind(Geometry::Primitives::capsule({}, radius, halfSegment));
		collider.setGroups({"Physics"});
		sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {24, 0.5f, 16}});
		floor.transform().place({0, -0.25f, 0});
		sparkle_test::collision::addPhysicalMesh(ramp, sparkle_test::collision::Box{{}, {run / std::cos(radians), thickness, 6}});
		ramp.transform().place({run / 2 + thickness / 2 * std::sin(radians), height / 2 - thickness / 2 * std::cos(radians), 0});
		ramp.transform().rotate({0, 0, angle});
		sparkle_test::collision::addPhysicalMesh(platform, sparkle_test::collision::Box{{}, {6, height, 6}});
		platform.transform().place({run + 3, height / 2, 0});
		body.transform().place(descending ? Vector3{5.5f, height + halfHeight, 0} : Vector3{-1.5f, halfHeight, diagonal ? -2.0f : 0.0f});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setMaxSlopeAngle(50);
		physics.setStepHeight(0.35f);
		yawFixture(floor, yaw);
		yawFixture(ramp, yaw);
		yawFixture(platform, yaw);
		yawFixture(body, yaw);
		engine.addEntity(&floor);
		engine.addEntity(&ramp);
		engine.addEntity(&platform);
		engine.addEntity(&body);
		const double nx = -std::sin(radians);
		const double ny = std::cos(radians);
		std::size_t interiorSamples = 0;
		for (int tick = 0; tick < 200; ++tick)
		{
			const auto previous = yawVector(body.transform().position(), -yaw);
			Vector3 direction = tick >= 10 && tick < 180 ? Vector3{descending ? -2.8f : 2.8f, 0, diagonal ? 0.65f : 0.0f} : Vector3{};
			direction.y = physics.isGrounded() ? 0 : physics.velocity().y;
			physics.setVelocity(yawVector(direction, yaw));
			UpdateContext context{delta * (tick + 1), delta};
			engine.updateState(context);
			const auto position = yawVector(body.transform().position(), -yaw);
			EXPECT_EQ(collider.penetrationCount(), 0u) << tick << " angle=" << angle << " position=" << position;
			// Exclude the two finite ramp edges from the infinite-plane oracle.
			if (position.x > 0.7f && position.x < run - 0.7f && std::abs(position.z) < 2.5f)
			{
				++interiorSamples;
				EXPECT_TRUE(physics.isGrounded()) << tick << " angle=" << angle;
				EXPECT_NEAR(minimumPlaneDistance(collider.mesh(), position, nx, ny), 0, 2e-3) << tick << " angle=" << angle;
				const auto normal = yawVector(physics.grounded().normal(), -yaw);
				EXPECT_NEAR(normal.x, nx, 2e-3) << tick;
				EXPECT_NEAR(normal.y, ny, 2e-3) << tick;
				EXPECT_NEAR(normal.z, 0, 2e-3) << tick;
				if (previous.x > 0.7f && previous.x < run - 0.7f && tick >= 10 && tick < 180)
				{
					const auto displacement = position - previous;
					const double speed = std::sqrt(direction.x * direction.x + direction.z * direction.z);
					EXPECT_NEAR(nx * displacement.x + ny * displacement.y, 0, 2e-3) << tick;
					EXPECT_NEAR(displacement.length(), speed * 0.02, 2e-3) << tick;
					EXPECT_NEAR(physics.velocity().length(), speed, 2e-3) << tick;
					EXPECT_GT(descending ? -displacement.x : displacement.x, 0) << tick;
				}
			}
		}
		EXPECT_GT(interiorSamples, 10u);
		const auto end = yawVector(body.transform().position(), -yaw);
		EXPECT_TRUE(physics.isGrounded()) << end;
		if (descending)
		{
			EXPECT_LT(end.x, -0.5f);
			EXPECT_NEAR(end.y, halfHeight, 2e-3);
		}
		else
		{
			EXPECT_GT(end.x, 4.5f);
			EXPECT_NEAR(end.y, height + halfHeight, 2e-3);
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsShallowRamp)
	{
		capsuleRampTicks(15);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsFortyFiveDegreeRamp)
	{
		capsuleRampTicks(45);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsSlopeAtConfiguredLimit)
	{
		capsuleRampTicks(50);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleDescendsFortyFiveDegreeRamp)
	{
		capsuleRampTicks(45, true);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsDiagonalRamp)
	{
		capsuleRampTicks(45, false, true);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsThirtyDegreeRamp)
	{
		capsuleRampTicks(30);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleDescendsShallowRamp)
	{
		capsuleRampTicks(15, true);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleDescendsThirtyDegreeRamp)
	{
		capsuleRampTicks(30, true);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleDescendsSlopeAtConfiguredLimit)
	{
		capsuleRampTicks(50, true);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleDescendsDiagonalRamp)
	{
		capsuleRampTicks(45, true, true);
	}

	// Register each orientation and traversal separately so that a slow or
	// failing case cannot hide the remaining configurations behind one timeout.
	struct StairTraversalCase
	{
		bool descending;
		bool diagonal;
		float rise;
	};

	class RotatedStairTraversalTest : public testing::TestWithParam<std::tuple<float, StairTraversalCase>>
	{
	};

	TEST_P(RotatedStairTraversalTest, Traverses)
	{
		const auto &[yaw, traversal] = GetParam();
		capsuleStairTicks(traversal.descending, traversal.diagonal, traversal.rise, yaw);
	}

	INSTANTIATE_TEST_SUITE_P(
		Orientations,
		RotatedStairTraversalTest,
		testing::Combine(
			testing::Values(-45.0f, 30.0f, 45.0f, 90.0f),
			testing::Values(
				StairTraversalCase{false, false, 0.25f},
				StairTraversalCase{true, false, 0.25f},
				StairTraversalCase{false, true, 0.25f},
				StairTraversalCase{false, false, 0.35f},
				StairTraversalCase{true, false, 0.35f},
				StairTraversalCase{false, false, 0.351f})));

	class RotatedRampTraversalTest : public testing::TestWithParam<std::tuple<float, float, bool, bool>>
	{
	};

	TEST_P(RotatedRampTraversalTest, Traverses)
	{
		const auto &[yaw, angle, descending, diagonal] = GetParam();
		SCOPED_TRACE(angle);
		capsuleRampTicks(angle, descending, diagonal, yaw);
	}

	INSTANTIATE_TEST_SUITE_P(
		Orientations,
		RotatedRampTraversalTest,
		testing::Combine(testing::Values(-45.0f, 30.0f, 45.0f, 90.0f), testing::Values(15.0f, 45.0f, 50.0f), testing::Bool(), testing::Bool()));

	TEST(PhysicsMotionIntegrationTest, GravityMatchesDiscreteTrajectoryAtMultipleTickRates)
	{
		for (const int milliseconds : {5, 10, 20, 50})
		{
			SCOPED_TRACE(milliseconds);
			Simulation engine;
			auto &system = engine.addSystem<PhysicsSystem3D>();
			system.setGravityForce({0, -10, 0});
			Entity3D body("body");
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setVelocity({2, 4, -1});
			engine.addEntity(&body);
			const auto delta = std::chrono::milliseconds(milliseconds);
			const double dt = milliseconds / 1000.0;
			for (int tick = 1; tick <= 1000 / milliseconds; ++tick)
			{
				UpdateContext context{delta * tick, delta};
				engine.updateState(context);
				const auto position = body.transform().position();
				const double time = tick * dt;
				// Semi-implicit Euler: sum v_0 + k*a*dt for k=1..tick.
				EXPECT_NEAR(position.x, 2 * time, 2e-4) << tick;
				EXPECT_NEAR(position.y, 4 * time - 5 * dt * dt * tick * (tick + 1), 2e-4) << tick;
				EXPECT_NEAR(position.z, -time, 2e-4) << tick;
				EXPECT_NEAR(physics.velocity().y, 4 - 10 * time, 2e-4) << tick;
				EXPECT_FALSE(physics.isGrounded()) << tick;
			}
		}
	}

	void capsuleCeilingTraversal(bool slope, bool obstructed, int milliseconds)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("capsule"), floor("floor"), obstacle("obstacle"), ceiling("ceiling"), platform("platform");
		constexpr float radius = 0.35f;
		constexpr float halfSegment = 0.45f;
		constexpr float halfHeight = radius + halfSegment;
		constexpr float rise = 0.30f;
		constexpr float run = 1;
		constexpr float thickness = 0.2f;
		const float clearance = obstructed ? 0.15f : 0.45f;
		const float ceilingBottom = 2 * halfHeight + clearance;
		auto &collider = body.addComponent<MeshCollider>();
		collider.bind(Geometry::Primitives::capsule({}, radius, halfSegment));
		collider.setGroups({"Physics"});
		sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {16, 0.5f, 8}});
		floor.transform().place({0, -0.25f, 0});
		if (slope)
		{
			const float angle = std::atan(rise / run);
			sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Box{{}, {run / std::cos(angle), thickness, 5}});
			obstacle.transform().place({run / 2 + thickness / 2 * std::sin(angle), rise / 2 - thickness / 2 * std::cos(angle), 0});
			obstacle.transform().rotate({0, 0, angle * 180 / std::numbers::pi_v<float>});
		}
		else
		{
			sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Box{{}, {run, rise, 5}});
			obstacle.transform().place({run / 2, rise / 2, 0});
		}
		sparkle_test::collision::addPhysicalMesh(platform, sparkle_test::collision::Box{{}, {5, rise, 5}});
		platform.transform().place({run + 2.5f, rise / 2, 0});
		// Cover the entire path so a false traversal cannot escape the oracle.
		sparkle_test::collision::addPhysicalMesh(ceiling, sparkle_test::collision::Box{{}, {12, 0.04f, 6}});
		ceiling.transform().place({1, ceilingBottom + 0.02f, 0});
		body.transform().place({-1.5f, halfHeight, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		physics.setStepHeight(0.35f);
		engine.addEntity(&floor);
		engine.addEntity(&obstacle);
		engine.addEntity(&ceiling);
		engine.addEntity(&platform);
		engine.addEntity(&body);
		const auto delta = std::chrono::milliseconds(milliseconds);
		for (int tick = 1; tick <= 2200 / milliseconds; ++tick)
		{
			physics.setVelocity({tick * milliseconds > 100 ? 3.0f : 0.0f, physics.isGrounded() ? 0.0f : physics.velocity().y, 0});
			UpdateContext context{delta * tick, delta};
			engine.updateState(context);
			const auto position = body.transform().position();
			EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
			EXPECT_LE(position.y + halfHeight, ceilingBottom + 2e-3f) << tick;
		}
		const auto end = body.transform().position();
		if (obstructed)
		{
			EXPECT_LT(end.x, run);
			EXPECT_LT(end.y, halfHeight + rise);
		}
		else
		{
			EXPECT_GT(end.x, run + 0.5f);
			EXPECT_NEAR(end.y, halfHeight + rise, 2e-3);
			EXPECT_TRUE(physics.isGrounded());
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleCannotTraverseThinCeilingWhileStepping)
	{
		for (const int milliseconds : {10, 20, 50})
		{
			SCOPED_TRACE(milliseconds);
			capsuleCeilingTraversal(false, true, milliseconds);
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleCannotTraverseThinCeilingWhileClimbingSlope)
	{
		for (const int milliseconds : {10, 20, 50})
		{
			SCOPED_TRACE(milliseconds);
			capsuleCeilingTraversal(true, true, milliseconds);
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleTraversesStepAndSlopeWithSufficientHeadroom)
	{
		for (const bool slope : {false, true})
		{
			SCOPED_TRACE(slope);
			capsuleCeilingTraversal(slope, false, 20);
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleSnapDownIsBoundedAndLargeDropsFall)
	{
		for (const float drop : {0.25f, 0.349f, 0.35f, 0.351f, 0.55f})
		{
			SCOPED_TRACE(drop);
			Simulation engine;
			engine.addSystem<PhysicsSystem3D>();
			Entity3D body("capsule"), lower("lower"), upper("upper");
			constexpr float halfHeight = 0.8f;
			constexpr float stepLimit = 0.35f;
			constexpr auto delta = std::chrono::milliseconds(20);
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(Geometry::Primitives::capsule({}, 0.35f, 0.45f));
			collider.setGroups({"Physics"});
			sparkle_test::collision::addPhysicalMesh(lower, sparkle_test::collision::Box{{}, {14, 0.5f, 6}});
			lower.transform().place({0, -0.25f, 0});
			sparkle_test::collision::addPhysicalMesh(upper, sparkle_test::collision::Box{{}, {6, drop, 6}});
			upper.transform().place({-3, drop / 2, 0});
			body.transform().place({-1.5f, drop + halfHeight, 0});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setStepHeight(stepLimit);
			engine.addEntity(&lower);
			engine.addEntity(&upper);
			engine.addEntity(&body);
			std::size_t airborne = 0;
			for (int tick = 1; tick <= 150; ++tick)
			{
				const auto previous = body.transform().position();
				const bool wasGrounded = physics.isGrounded();
				physics.setVelocity({tick > 10 && tick < 120 ? 2.0f : 0.0f, wasGrounded ? 0.0f : physics.velocity().y, 0});
				UpdateContext context{delta * tick, delta};
				engine.updateState(context);
				const auto position = body.transform().position();
				EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
				EXPECT_GE(position.y, halfHeight - 2e-3f) << tick;
				EXPECT_LE(position.y, previous.y + 2e-3f) << tick;
				if (wasGrounded)
				{
					EXPECT_GE(position.y - previous.y, -stepLimit - 2e-3f) << tick;
				}
				if (tick > 10 && !physics.isGrounded())
				{
					++airborne;
				}
				if (tick > 10 && drop <= stepLimit)
				{
					EXPECT_TRUE(physics.isGrounded()) << tick;
				}
			}
			if (drop > stepLimit)
			{
				EXPECT_GT(airborne, 0u);
			}
			EXPECT_GT(body.transform().position().x, 1);
			EXPECT_NEAR(body.transform().position().y, halfHeight, 2e-3);
			EXPECT_TRUE(physics.isGrounded());
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsStepAtConfiguredLimit)
	{
		capsuleStairTicks(false, false, 0.35f);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleClimbsStepJustBelowConfiguredLimit)
	{
		capsuleStairTicks(false, false, 0.349f);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleDescendsStepAtConfiguredLimit)
	{
		capsuleStairTicks(true, false, 0.35f);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleRejectsStepJustAboveConfiguredLimit)
	{
		capsuleStairTicks(false, false, 0.351f);
		capsuleStairTicks(false, false, 0.36f);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleSteepSlopeCannotBeClimbedAsRepeatedSteps)
	{
		for (const float angle : {50.1f, 60.0f})
		{
			for (const float stepHeight : {0.0f, 0.35f})
			{
				SCOPED_TRACE(angle);
				SCOPED_TRACE(stepHeight);
				Simulation engine;
				engine.addSystem<PhysicsSystem3D>();
				Entity3D body("capsule"), floor("floor"), ramp("ramp");
				constexpr float halfHeight = 0.8f;
				constexpr float run = 4;
				constexpr float thickness = 0.2f;
				constexpr auto delta = std::chrono::milliseconds(20);
				const float radians = angle * std::numbers::pi_v<float> / 180;
				const float height = run * std::tan(radians);
				auto &collider = body.addComponent<MeshCollider>();
				collider.bind(Geometry::Primitives::capsule({}, 0.35f, 0.45f));
				collider.setGroups({"Physics"});
				sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {24, 0.5f, 8}});
				floor.transform().place({0, -0.25f, 0});
				sparkle_test::collision::addPhysicalMesh(ramp, sparkle_test::collision::Box{{}, {run / std::cos(radians), thickness, 6}});
				ramp.transform().place({run / 2 + thickness / 2 * std::sin(radians), height / 2 - thickness / 2 * std::cos(radians), 0});
				ramp.transform().rotate({0, 0, angle});
				body.transform().place({-1.5f, halfHeight, 0});
				auto &physics = body.addComponent<PhysicsComponent3D>();
				physics.setGravityEnabled(true);
				physics.setMaxSlopeAngle(50);
				physics.setStepHeight(stepHeight);
				engine.addEntity(&floor);
				engine.addEntity(&ramp);
				engine.addEntity(&body);
				for (int tick = 1; tick <= 150; ++tick)
				{
					physics.setVelocity({tick > 10 ? 2.8f : 0.0f, physics.isGrounded() ? 0.0f : physics.velocity().y, 0});
					UpdateContext context{delta * tick, delta};
					engine.updateState(context);
					const auto position = body.transform().position();
					EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
					EXPECT_LT(position.x, 1.0f) << tick;
					EXPECT_LT(position.y, halfHeight + 0.6f) << tick;
					if (physics.isGrounded())
					{
						EXPECT_GE(physics.grounded().normal().y, std::cos(50 * std::numbers::pi_v<double> / 180) - 1e-6) << tick;
					}
				}
			}
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleJumpIsNotCancelledByGroundSnap)
	{
		for (const int milliseconds : {10, 20, 50})
		{
			SCOPED_TRACE(milliseconds);
			Simulation engine;
			auto &system = engine.addSystem<PhysicsSystem3D>();
			system.setGravityForce({0, -10, 0});
			Entity3D body("capsule"), floor("floor");
			constexpr float halfHeight = 0.8f;
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(Geometry::Primitives::capsule({}, 0.35f, 0.45f));
			collider.setGroups({"Physics"});
			sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {20, 0.5f, 10}});
			floor.transform().place({0, -0.25f, 0});
			body.transform().place({0, halfHeight, 0});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setStepHeight(0.35f);
			engine.addEntity(&floor);
			engine.addEntity(&body);
			const auto delta = std::chrono::milliseconds(milliseconds);
			UpdateContext initial{delta, delta};
			engine.updateState(initial);
			ASSERT_TRUE(physics.isGrounded());
			physics.setVelocity({2, 5, 0});
			const double dt = milliseconds / 1000.0;
			float highest = halfHeight;
			for (int tick = 1; tick <= 1500 / milliseconds; ++tick)
			{
				UpdateContext context{delta * (tick + 1), delta};
				engine.updateState(context);
				const auto position = body.transform().position();
				highest = (std::max)(highest, position.y);
				EXPECT_GE(position.y, halfHeight - 2e-3f) << tick;
				EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
				EXPECT_NEAR(position.x, 2 * tick * dt, 2e-3) << tick;
				if (tick * dt <= 0.8)
				{
					EXPECT_FALSE(physics.isGrounded()) << tick;
					// The launch tick begins grounded; gravity resumes on the next tick.
					EXPECT_NEAR(position.y, halfHeight + 5 * tick * dt - 5 * dt * dt * tick * (tick - 1), 2e-3) << tick;
				}
			}
			EXPECT_GT(highest, halfHeight + 1.0f);
			EXPECT_NEAR(body.transform().position().y, halfHeight, 2e-3);
			EXPECT_TRUE(physics.isGrounded());
			EXPECT_NEAR(physics.velocity().y, 0, 2e-3);
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleJumpSlidesAlongWallWithoutLosingTangentialVelocity)
	{
		for (const int milliseconds : {10, 20, 50})
		{
			for (const float approachDistance : {0.5f, 1.5f})
			{
				for (const float lateralSpeed : {-1.5f, 1.5f})
				{
					SCOPED_TRACE(milliseconds);
					SCOPED_TRACE(approachDistance);
					SCOPED_TRACE(lateralSpeed);
					Simulation engine;
					auto &system = engine.addSystem<PhysicsSystem3D>();
					system.setGravityForce({0, -10, 0});
					Entity3D body("capsule"), floor("floor"), wall("wall");
					constexpr float radius = 0.35f;
					constexpr float halfHeight = 0.8f;
					constexpr float forwardSpeed = 2;
					constexpr float jumpSpeed = 5;
					constexpr float contactX = -radius;
					const float startX = contactX - approachDistance;
					auto &collider = body.addComponent<MeshCollider>();
					collider.bind(Geometry::Primitives::capsule({}, radius, 0.45f));
					collider.setGroups({"Physics"});
					sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {20, 0.5f, 12}});
					floor.transform().place({0, -0.25f, 0});
					sparkle_test::collision::addPhysicalMesh(wall, sparkle_test::collision::Box{{}, {0.2f, 6, 12}});
					wall.transform().place({0.1f, 3, 0});
					body.transform().place({startX, halfHeight, 0});
					auto &physics = body.addComponent<PhysicsComponent3D>();
					physics.setGravityEnabled(true);
					physics.setStepHeight(0.35f);
					engine.addEntity(&floor);
					engine.addEntity(&wall);
					engine.addEntity(&body);
					const auto delta = std::chrono::milliseconds(milliseconds);
					const double dt = milliseconds / 1000.0;
					UpdateContext initial{delta, delta};
					engine.updateState(initial);
					ASSERT_TRUE(physics.isGrounded());
					physics.setVelocity({forwardSpeed, jumpSpeed, lateralSpeed});
					std::size_t airborneWallSamples = 0;
					for (int tick = 1; tick <= 1500 / milliseconds; ++tick)
					{
						UpdateContext context{delta * (tick + 1), delta};
						engine.updateState(context);
						const auto position = body.transform().position();
						const auto velocity = physics.velocity();
						const double time = tick * dt;
						const double ballisticY = halfHeight + jumpSpeed * time - 5 * dt * dt * tick * (tick - 1);
						EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
						EXPECT_NEAR(position.x, (std::min)(static_cast<double>(contactX), startX + forwardSpeed * time), 2e-3) << tick;
						EXPECT_NEAR(position.z, lateralSpeed * time, 2e-3) << tick;
						EXPECT_NEAR(velocity.z, lateralSpeed, 2e-3) << tick;
						EXPECT_NEAR(position.y, (std::max)(static_cast<double>(halfHeight), ballisticY), 2e-3) << tick;
						if (time > approachDistance / forwardSpeed + 1e-6)
						{
							EXPECT_NEAR(velocity.x, 0, 2e-3) << tick;
							if (ballisticY > halfHeight + 0.05)
							{
								++airborneWallSamples;
								EXPECT_FALSE(physics.isGrounded()) << tick;
								EXPECT_NEAR(velocity.y, jumpSpeed - 10 * dt * (tick - 1), 2e-3) << tick;
							}
						}
					}
					EXPECT_GT(airborneWallSamples, 0u);
					EXPECT_TRUE(physics.isGrounded());
					EXPECT_NEAR(physics.velocity().y, 0, 2e-3);
				}
			}
		}
	}

	TEST(PhysicsMotionIntegrationTest, FastCapsuleJumpCannotTunnelThroughThinCeiling)
	{
		for (const int milliseconds : {10, 20, 50, 100})
		{
			SCOPED_TRACE(milliseconds);
			Simulation engine;
			engine.addSystem<PhysicsSystem3D>();
			Entity3D body("capsule"), floor("floor"), ceiling("ceiling");
			constexpr float halfHeight = 0.8f;
			constexpr float ceilingBottom = 2 * halfHeight + 0.2f;
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(Geometry::Primitives::capsule({}, 0.35f, 0.45f));
			collider.setGroups({"Physics"});
			sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {12, 0.5f, 8}});
			floor.transform().place({0, -0.25f, 0});
			sparkle_test::collision::addPhysicalMesh(ceiling, sparkle_test::collision::Box{{}, {12, 0.02f, 8}});
			ceiling.transform().place({0, ceilingBottom + 0.01f, 0});
			body.transform().place({0, halfHeight, 0});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setStepHeight(0.35f);
			engine.addEntity(&floor);
			engine.addEntity(&ceiling);
			engine.addEntity(&body);
			const auto delta = std::chrono::milliseconds(milliseconds);
			UpdateContext initial{delta, delta};
			engine.updateState(initial);
			ASSERT_TRUE(physics.isGrounded());
			physics.setVelocity({0, 30, 0});
			float highest = halfHeight;
			for (int tick = 1; tick <= 1000 / milliseconds; ++tick)
			{
				UpdateContext context{delta * (tick + 1), delta};
				engine.updateState(context);
				const auto position = body.transform().position();
				highest = (std::max)(highest, position.y);
				EXPECT_LE(position.y + halfHeight, ceilingBottom + 2e-3f) << tick;
				EXPECT_GE(position.y, halfHeight - 2e-3f) << tick;
				EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
			}
			EXPECT_NEAR(highest + halfHeight, ceilingBottom, 2e-3);
			EXPECT_NEAR(body.transform().position().y, halfHeight, 2e-3);
			EXPECT_TRUE(physics.isGrounded());
		}
	}

	// These fixtures deliberately use the public ECS and simulation API. The
	// expected heights and bounds come from scene geometry, not the solver.
	void addTraversalRamp(Simulation &engine, Entity3D &ramp, float startX, float startY, float run, float rise)
	{
		constexpr float thickness = 0.2f;
		const float angle = std::atan(rise / run);
		sparkle_test::collision::addPhysicalMesh(ramp, sparkle_test::collision::Box{{}, {run / std::cos(angle), thickness, 6}});
		ramp.transform().place({startX + run / 2 + thickness / 2 * std::sin(angle), startY + rise / 2 - thickness / 2 * std::cos(angle), 0});
		ramp.transform().rotate({0, 0, angle * 180 / std::numbers::pi_v<float>});
		engine.addEntity(&ramp);
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleTraversesRampStairsAndOpposingRampInBothDirections)
	{
		for (const bool reverse : {false, true})
		{
			SCOPED_TRACE(reverse);
			Simulation engine;
			engine.addSystem<PhysicsSystem3D>();
			Entity3D body("capsule"), floor("floor"), firstRamp("first ramp"), landing("landing"), stair("stair"), upper("upper"), lastRamp("last ramp");
			constexpr float halfHeight = 0.8f;
			constexpr auto delta = std::chrono::milliseconds(20);
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(Geometry::Primitives::capsule({}, 0.35f, 0.45f));
			collider.setGroups({"Physics"});
			sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {30, 0.5f, 10}});
			floor.transform().place({0, -0.25f, 0});
			engine.addEntity(&floor);
			addTraversalRamp(engine, firstRamp, 0, 0, 2, 1);
			sparkle_test::collision::addPhysicalMesh(landing, sparkle_test::collision::Box{{}, {1, 1, 6}});
			landing.transform().place({2.5f, 0.5f, 0});
			engine.addEntity(&landing);
			sparkle_test::collision::addPhysicalMesh(stair, sparkle_test::collision::Box{{}, {1, 1.25f, 6}});
			stair.transform().place({3.5f, 0.625f, 0});
			engine.addEntity(&stair);
			sparkle_test::collision::addPhysicalMesh(upper, sparkle_test::collision::Box{{}, {1, 1.5f, 6}});
			upper.transform().place({4.5f, 0.75f, 0});
			engine.addEntity(&upper);
			addTraversalRamp(engine, lastRamp, 5, 1.5f, 3, -1.5f);
			body.transform().place({reverse ? 9.5f : -1.5f, halfHeight, 0});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setStepHeight(0.35f);
			engine.addEntity(&body);
			std::size_t upperSamples = 0;
			for (int tick = 1; tick <= 280; ++tick)
			{
				const auto previous = body.transform().position();
				const bool moving = tick > 10 && tick <= 250;
				physics.setVelocity({moving ? (reverse ? -2.8f : 2.8f) : 0.0f, physics.isGrounded() ? 0.0f : physics.velocity().y, 0});
				UpdateContext context{delta * tick, delta};
				engine.updateState(context);
				const auto position = body.transform().position();
				EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
				EXPECT_GE(position.y, halfHeight - 2e-3f) << tick;
				EXPECT_LE(position.y, halfHeight + 1.5f + 2e-3f) << tick;
				EXPECT_NEAR(position.z, 0, 2e-3) << tick;
				if (tick > 10)
				{
					EXPECT_TRUE(physics.isGrounded()) << tick;
					EXPECT_LE(std::abs(position.y - previous.y), 0.35f + 2e-3f) << tick;
					EXPECT_GE((reverse ? -1 : 1) * (position.x - previous.x), -2e-3f) << tick;
					EXPECT_LE(std::abs(position.x - previous.x), 2.8f * 0.02f + 2e-3f) << tick;
				}
				if (position.x > 4.36f && position.x < 4.64f)
				{
					++upperSamples;
					EXPECT_NEAR(position.y, halfHeight + 1.5f, 2e-3) << tick;
				}
			}
			EXPECT_GT(upperSamples, 0u);
			const auto end = body.transform().position();
			EXPECT_TRUE(reverse ? end.x < -0.5f : end.x > 8.5f);
			EXPECT_NEAR(end.y, halfHeight, 2e-3);
			EXPECT_TRUE(physics.isGrounded());
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleFollowsRampWhileSlidingAlongWall)
	{
		for (const bool descending : {false, true})
		{
			SCOPED_TRACE(descending);
			Simulation engine;
			engine.addSystem<PhysicsSystem3D>();
			Entity3D body("capsule"), floor("floor"), ramp("ramp"), platform("platform"), wall("wall");
			constexpr float radius = 0.35f;
			constexpr float halfHeight = 0.8f;
			constexpr float wallFace = 1.0f;
			constexpr auto delta = std::chrono::milliseconds(20);
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(Geometry::Primitives::capsule({}, radius, 0.45f));
			collider.setGroups({"Physics"});
			sparkle_test::collision::addPhysicalMesh(floor, sparkle_test::collision::Box{{}, {24, 0.5f, 10}});
			floor.transform().place({0, -0.25f, 0});
			engine.addEntity(&floor);
			addTraversalRamp(engine, ramp, 0, 0, 4, 2);
			sparkle_test::collision::addPhysicalMesh(platform, sparkle_test::collision::Box{{}, {6, 2, 6}});
			platform.transform().place({7, 1, 0});
			engine.addEntity(&platform);
			sparkle_test::collision::addPhysicalMesh(wall, sparkle_test::collision::Box{{}, {20, 8, 0.4f}});
			wall.transform().place({2, 3, wallFace + 0.2f});
			engine.addEntity(&wall);
			body.transform().place({descending ? 5.5f : -1.5f, halfHeight + (descending ? 2.0f : 0.0f), 0});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setStepHeight(0.35f);
			engine.addEntity(&body);
			const double nx = -1 / std::sqrt(5.0);
			const double ny = 2 / std::sqrt(5.0);
			std::size_t wallRampSamples = 0;
			for (int tick = 1; tick <= 210; ++tick)
			{
				physics.setVelocity({tick > 10 && tick < 190 ? (descending ? -2.8f : 2.8f) : 0.0f, physics.isGrounded() ? 0.0f : physics.velocity().y, tick > 10 && tick < 190 ? 1.4f : 0.0f});
				UpdateContext context{delta * tick, delta};
				engine.updateState(context);
				const auto position = body.transform().position();
				EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
				EXPECT_LE(position.z + radius, wallFace + 2e-3f) << tick;
				if (position.x > 0.7f && position.x < 3.3f)
				{
					EXPECT_TRUE(physics.isGrounded()) << tick;
					EXPECT_NEAR(minimumPlaneDistance(collider.mesh(), position, nx, ny), 0, 2e-3) << tick;
					if (position.z > wallFace - radius - 0.01f)
					{
						++wallRampSamples;
						EXPECT_NEAR(physics.velocity().z, 0, 2e-3) << tick;
					}
				}
			}
			EXPECT_GT(wallRampSamples, 10u);
			const auto end = body.transform().position();
			EXPECT_TRUE(descending ? end.x < -0.5f : end.x > 4.5f);
			EXPECT_NEAR(end.y, halfHeight + (descending ? 0.0f : 2.0f), 2e-3);
			EXPECT_TRUE(physics.isGrounded());
		}
	}

	TEST(PhysicsMotionIntegrationTest, CapsuleSupportLifecycleDuringMotion)
	{
		for (const int action : {0, 1, 2, 3, 4})
		{
			SCOPED_TRACE(action);
			Simulation engine;
			engine.addSystem<PhysicsSystem3D>();
			Entity3D body("capsule"), lower("lower");
			auto upper = std::make_unique<Entity3D>("upper");
			constexpr float halfHeight = 0.8f;
			constexpr auto delta = std::chrono::milliseconds(20);
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(Geometry::Primitives::capsule({}, 0.35f, 0.45f));
			collider.setGroups({"Physics"});
			sparkle_test::collision::addPhysicalMesh(lower, sparkle_test::collision::Box{{}, {30, 0.5f, 10}});
			lower.transform().place({0, -0.25f, 0});
			auto &support = sparkle_test::collision::addPhysicalMesh(*upper, sparkle_test::collision::Box{{}, {12, 0.5f, 8}});
			upper->transform().place({0, 1.75f, 0});
			body.transform().place({-2, 2 + halfHeight, 0});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setStepHeight(0.35f);
			engine.addEntity(&lower);
			engine.addEntity(upper.get());
			engine.addEntity(&body);
			for (int tick = 1; tick <= 10; ++tick)
			{
				physics.setVelocity({1, 0, 0});
				UpdateContext context{delta * tick, delta};
				engine.updateState(context);
			}
			ASSERT_TRUE(physics.isGrounded());
			ASSERT_EQ(physics.grounded().support(), &support);
			ASSERT_TRUE(support.supportedObjects().contains(&physics));
			int exits = 0, entries = 0;
			auto exit = physics.grounded().OnUngrounded().subscribe([&](const Collider *) {
				++exits;
			});
			auto entry = physics.grounded().OnGrounded().subscribe([&](const Collider *) {
				++entries;
			});
			if (action == 0)
			{
				support.unbind();
			}
			else if (action == 1)
			{
				support.deactivate();
			}
			else if (action == 2)
			{
				upper->transform().place({100, 1.75f, 0});
			}
			else if (action == 3)
			{
				support.bind(Geometry::Primitives::box({100, 0, 0}, {12, 0.5f, 8}));
			}
			else
			{
				engine.removeEntity(upper.get());
				upper.reset();
			}
			std::size_t airborne = 0;
			for (int tick = 11; tick <= 100; ++tick)
			{
				const auto previous = body.transform().position();
				physics.setVelocity({1, physics.isGrounded() ? 0.0f : physics.velocity().y, 0});
				UpdateContext context{delta * tick, delta};
				engine.updateState(context);
				const auto position = body.transform().position();
				EXPECT_EQ(collider.penetrationCount(), 0u) << tick;
				EXPECT_LE(position.y, previous.y + 2e-3f) << tick;
				EXPECT_GE(position.y, halfHeight - 2e-3f) << tick;
				EXPECT_NEAR(position.x - previous.x, 0.02, 2e-3) << tick;
				if (!physics.isGrounded())
				{
					++airborne;
				}
			}
			EXPECT_GT(airborne, 0u);
			EXPECT_EQ(exits, 1);
			EXPECT_EQ(entries, 1);
			EXPECT_TRUE(physics.isGrounded());
			EXPECT_EQ(physics.grounded().support(), lower.getComponent<MeshCollider>());
			EXPECT_NEAR(body.transform().position().y, halfHeight, 2e-3);
			if (upper)
			{
				EXPECT_TRUE(support.supportedObjects().empty());
			}
		}
	}

	TEST(PhysicsMotionIntegrationTest, SeededCapsuleMotionAcrossMeshSeamsHasNoDrift)
	{
		for (const unsigned seed : {47u, 143u, 2026u})
		{
			SCOPED_TRACE(seed);
			Simulation engine;
			engine.addSystem<PhysicsSystem3D>();
			Entity3D body("capsule");
			const float radius = seed == 47 ? 0.25f : (seed == 143 ? 0.35f : 0.5f);
			const float halfSegment = seed == 47 ? 0.6f : (seed == 143 ? 0.45f : 0.3f);
			const float halfHeight = radius + halfSegment;
			const int segments = seed == 47 ? 8 : (seed == 143 ? 16 : 32);
			auto &collider = body.addComponent<MeshCollider>();
			collider.bind(Geometry::Primitives::capsule({}, radius, halfSegment, segments, 4));
			collider.setGroups({"Physics"});
			std::vector<std::unique_ptr<Entity3D>> tiles;
			for (int x = -2; x < 2; ++x)
			{
				for (int z = -2; z < 2; ++z)
				{
					auto tile = std::make_unique<Entity3D>("tile");
					sparkle_test::collision::addPhysicalMesh(*tile, sparkle_test::collision::Box{{}, {4, 0.5f, 4}});
					tile->transform().place({4.0f * (x + 0.5f), -0.25f, 4.0f * (z + 0.5f)});
					engine.addEntity(tile.get());
					tiles.push_back(std::move(tile));
				}
			}
			body.transform().place({0, halfHeight, 0});
			auto &physics = body.addComponent<PhysicsComponent3D>();
			physics.setGravityEnabled(true);
			physics.setStepHeight(0.35f);
			engine.addEntity(&body);
			std::mt19937 random(seed);
			std::chrono::milliseconds elapsed{0};
			double expectedX = 0, expectedZ = 0;
			std::size_t changes = 0;
			const Collider *previousSupport = nullptr;
			// Repeated out-and-back pairs stay on the finite tiled plane.
			for (int pair = 0; pair < 60; ++pair)
			{
				const float vx = static_cast<float>(static_cast<int>(random() % 9) - 4) * 0.5f;
				const float vz = static_cast<float>(static_cast<int>(random() % 9) - 4) * 0.5f;
				const auto delta = std::chrono::milliseconds(5 + static_cast<int>(random() % 46));
				const double dt = delta.count() / 1000.0;
				for (const int sign : {1, -1})
				{
					for (int tick = 0; tick < 12; ++tick)
					{
						physics.setVelocity({sign * vx, 0, sign * vz});
						elapsed += delta;
						UpdateContext context{elapsed, delta};
						engine.updateState(context);
						expectedX += sign * vx * dt;
						expectedZ += sign * vz * dt;
						const auto position = body.transform().position();
						EXPECT_NEAR(position.x, expectedX, 2e-3) << pair << " tick=" << tick;
						EXPECT_NEAR(position.z, expectedZ, 2e-3) << pair << " tick=" << tick;
						EXPECT_NEAR(position.y, halfHeight, 2e-3) << pair << " tick=" << tick;
						EXPECT_TRUE(physics.isGrounded()) << pair << " tick=" << tick;
						EXPECT_NEAR(physics.velocity().y, 0, 2e-3);
						EXPECT_EQ(collider.penetrationCount(), 0u);
						const auto *support = physics.grounded().support();
						if (support != previousSupport)
						{
							++changes;
							previousSupport = support;
						}
					}
				}
			}
			EXPECT_GT(changes, 1u);
			EXPECT_NEAR(body.transform().position().x, 0, 2e-3);
			EXPECT_NEAR(body.transform().position().z, 0, 2e-3);
		}
	}

	TEST(PhysicsMotionIntegrationTest, CustomGravityAndNoImplicitSystem)
	{
		Simulation engine;
		Entity3D body("body");
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setGravityEnabled(true);
		engine.addEntity(&body);
		step(engine);
		EXPECT_EQ(body.transform().position(), Vector3{});
		auto &system = engine.addSystem<PhysicsSystem3D>();
		system.setGravityForce({2, -3, 4});
		step(engine);
		EXPECT_EQ(physics.velocity(), Vector3(2, -3, 4));
		EXPECT_EQ(body.transform().position(), Vector3(2, -3, 4));
		physics.setGravityEnabled(false);
		step(engine);
		EXPECT_EQ(physics.velocity(), Vector3(2, -3, 4));
	}

	TEST(PhysicsMotionIntegrationTest, VelocityAdditionAndTraversalConfiguration)
	{
		PhysicsComponent3D physics;
		EXPECT_FALSE(physics.isGravityEnabled());
		EXPECT_EQ(physics.stepHeight(), 0);
		EXPECT_EQ(physics.maxSlopeAngle(), 50);
		physics.setVelocity({1, 2, 3});
		physics.addVelocity({1, 0, -1});
		EXPECT_EQ(physics.velocity(), Vector3(2, 2, 2));
		physics.addAngularVelocity({0, 1, 0});
		EXPECT_EQ(physics.angularVelocity(), Vector3(0, 1, 0));
		EXPECT_THROW(physics.setStepHeight(-1), std::invalid_argument);
		EXPECT_THROW(physics.setMaxSlopeAngle(90), std::invalid_argument);
	}

	TEST(PhysicsMotionIntegrationTest, FreeTranslationAndRotation)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body");
		auto &physics = body.addComponent<PhysicsComponent3D>();
		engine.addEntity(&body);
		physics.setVelocity({2, -1, 3});
		physics.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		step(engine);
		EXPECT_EQ(body.transform().position(), Vector3(2, -1, 3));
		EXPECT_NEAR(body.transform().eulerRotation().z, 90, 1e-4);
		EXPECT_EQ(system.statistics().activeBodies, 1u);
		physics.setVelocity({});
		physics.setAngularVelocity({});
		step(engine);
		EXPECT_EQ(system.statistics().activeBodies, 0u);
		EXPECT_EQ(system.statistics().casts, 0u);
		EXPECT_EQ(body.transform().position(), Vector3(2, -1, 3));
	}

	TEST(PhysicsMotionIntegrationTest, StopsFastSphereAgainstStaticSphere)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), wall("obstacle");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Sphere{{}, 0.5f});
		sparkle_test::collision::addPhysicalMesh(wall, sparkle_test::collision::Sphere{{}, 0.5f});
		wall.transform().place({5, 0, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setVelocity({100, 0, 0});
		engine.addEntity(&body);
		engine.addEntity(&wall);
		step(engine);
		EXPECT_NEAR(body.transform().position().x, 4, 1e-4);
		EXPECT_NEAR(physics.velocity().length(), 0, 1e-5);
		EXPECT_EQ(body.getComponent<MeshCollider>()->contactCount(), 1u);
		EXPECT_EQ(wall.getComponent<MeshCollider>()->contactCount(), 1u);
	}

	TEST(PhysicsMotionIntegrationTest, CommonTranslationRechecksRelativeMotionAfterStaticImpact)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D lead("lead"), trailing("trailing"), wall("wall");
		lead.transform().place({2, 0, 0});
		wall.transform().place({5, 0, 0});
		for (auto *entity : {&lead, &trailing, &wall})
		{
			sparkle_test::collision::addPhysicalMesh(*entity, sparkle_test::collision::Sphere{{}, 0.5f});
		}
		auto &first = lead.addComponent<PhysicsComponent3D>();
		auto &second = trailing.addComponent<PhysicsComponent3D>();
		first.setVelocity({10, 0, 0});
		second.setVelocity({10, 0, 0});
		engine.addEntity(&lead);
		engine.addEntity(&trailing);
		engine.addEntity(&wall);
		step(engine);
		EXPECT_NEAR(lead.transform().position().x, 4, 1e-4);
		EXPECT_NEAR(trailing.transform().position().x, 3, 1e-4);
		EXPECT_EQ(first.velocity(), Vector3{});
		EXPECT_EQ(second.velocity(), Vector3{});
		EXPECT_GE(system.statistics().casts, 2u);
		EXPECT_EQ(system.statistics().penetrationPairs, 0u);
	}

	TEST(PhysicsMotionIntegrationTest, AngularSweepStopsAtFacetedContact)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D bar("bar"), obstacle("sphere");
		sparkle_test::collision::addPhysicalMesh(bar, sparkle_test::collision::Box{{}, {4, 0.2f, 0.2f}});
		sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Sphere{{}, 0.25f});
		obstacle.transform().place({0, 1.5f, 0});
		auto &physics = bar.addComponent<PhysicsComponent3D>();
		physics.setAngularVelocity({0, 0, std::numbers::pi_v<float>});
		engine.addEntity(&bar);
		engine.addEntity(&obstacle);
		step(engine);
		EXPECT_NEAR(bar.transform().eulerRotation().z, firstBarContactAngle(bar, obstacle), 1e-3);
		EXPECT_EQ(physics.angularVelocity(), Vector3{});
		EXPECT_EQ(bar.transform().position(), Vector3{});
		EXPECT_EQ(bar.getComponent<MeshCollider>()->contactCount(), 1u);
		EXPECT_EQ(obstacle.getComponent<MeshCollider>()->contactCount(), 1u);
	}

	TEST(PhysicsMotionIntegrationTest, OpposingDiagonalVelocitiesKeepTangent)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D a("a"), b("b");
		sparkle_test::collision::addPhysicalMesh(a, sparkle_test::collision::Sphere{{}, 0.5f});
		sparkle_test::collision::addPhysicalMesh(b, sparkle_test::collision::Sphere{{}, 0.5f});
		a.transform().place({-2, 0, 0});
		b.transform().place({2, 0, 0});
		auto &pa = a.addComponent<PhysicsComponent3D>();
		auto &pb = b.addComponent<PhysicsComponent3D>();
		pa.setVelocity({3, 1, 0});
		pb.setVelocity({-3, 1, 0});
		engine.addEntity(&a);
		engine.addEntity(&b);
		step(engine);
		EXPECT_NEAR(a.transform().position().x, -0.5, 1e-4);
		EXPECT_NEAR(b.transform().position().x, 0.5, 1e-4);
		EXPECT_NEAR(a.transform().position().y, 1, 1e-4);
		EXPECT_NEAR(b.transform().position().y, 1, 1e-4);
		EXPECT_EQ(pa.velocity(), Vector3(0, 1, 0));
		EXPECT_EQ(pb.velocity(), Vector3(0, 1, 0));
		EXPECT_EQ(a.getComponent<MeshCollider>()->contactCount(), 1u);
		EXPECT_EQ(b.getComponent<MeshCollider>()->contactCount(), 1u);
	}

	TEST(PhysicsMotionIntegrationTest, SlidingContactPersistsUntilSeparation)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), wall("wall");
		auto &moving = sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{});
		auto &fixed = sparkle_test::collision::addPhysicalMesh(wall, sparkle_test::collision::Box{{}, {1, 8, 2}});
		body.transform().place({-2, 0, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setVelocity({2, 1, 0});
		engine.addEntity(&body);
		engine.addEntity(&wall);
		int entries = 0, exits = 0;
		auto entry = moving.OnEntry().subscribe([&](const CollisionHit &hit) {
			EXPECT_EQ(hit.other.collider, &fixed);
			++entries;
		});
		auto exit = moving.OnExit().subscribe([&](const CollisionHit &) {
			++exits;
		});
		step(engine);
		EXPECT_EQ(physics.velocity(), Vector3(0, 1, 0));
		EXPECT_EQ(moving.contactCount(), 1u);
		EXPECT_EQ(fixed.contactCount(), 1u);
		EXPECT_EQ(entries, 1);
		EXPECT_EQ(exits, 0);
		step(engine);
		EXPECT_NEAR(body.transform().position().y, 2, 1e-4);
		EXPECT_EQ(moving.contactCount(), 1u);
		EXPECT_EQ(entries, 1);
		EXPECT_EQ(exits, 0);
		EXPECT_EQ(system.statistics().penetrationCorrections, 0u);
		physics.setVelocity({-1, 0, 0});
		step(engine);
		EXPECT_EQ(moving.contactCount(), 0u);
		EXPECT_EQ(fixed.contactCount(), 0u);
		EXPECT_EQ(entries, 1);
		EXPECT_EQ(exits, 1);
	}

	TEST(PhysicsMotionIntegrationTest, SimultaneousRotationsWithOverlappingSweepBounds)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D a("first"), b("second");
		sparkle_test::collision::addPhysicalMesh(a, sparkle_test::collision::Sphere{{}, 0.5f});
		sparkle_test::collision::addPhysicalMesh(b, sparkle_test::collision::Sphere{{}, 0.5f});
		a.transform().place({-0.65f, 0, 0});
		b.transform().place({0.65f, 0, 0});
		auto &pa = a.addComponent<PhysicsComponent3D>();
		auto &pb = b.addComponent<PhysicsComponent3D>();
		pa.setAngularVelocity({0, 0, 0.4f});
		pb.setAngularVelocity({0, 0, -0.5f});
		engine.addEntity(&a);
		engine.addEntity(&b);
		ASSERT_NO_THROW(step(engine));
		EXPECT_NEAR(a.transform().eulerRotation().z, 0.4 * 180 / std::numbers::pi, 1e-4);
		EXPECT_NEAR(b.transform().eulerRotation().z, -0.5 * 180 / std::numbers::pi, 1e-4);
		EXPECT_EQ(pa.angularVelocity(), Vector3(0, 0, 0.4f));
		EXPECT_EQ(pb.angularVelocity(), Vector3(0, 0, -0.5f));
	}

	TEST(PhysicsMotionIntegrationTest, RotatingBarHitsAnotherRotatingBody)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D bar("bar"), sphere("sphere");
		sparkle_test::collision::addPhysicalMesh(bar, sparkle_test::collision::Box{{}, {4, 0.2f, 0.2f}});
		sparkle_test::collision::addPhysicalMesh(sphere, sparkle_test::collision::Sphere{{}, 0.25f});
		sphere.transform().place({0, 1.5f, 0});
		auto &pa = bar.addComponent<PhysicsComponent3D>();
		auto &pb = sphere.addComponent<PhysicsComponent3D>();
		pa.setAngularVelocity({0, 0, std::numbers::pi_v<float>});
		pb.setAngularVelocity({0, 0, 0.5f});
		engine.addEntity(&bar);
		engine.addEntity(&sphere);
		const auto expected = firstBarContactAngle(bar, sphere);
		ASSERT_NO_THROW(step(engine));
		EXPECT_NEAR(bar.transform().eulerRotation().z, expected, 1e-3);
		EXPECT_EQ(pa.angularVelocity(), Vector3{});
		EXPECT_EQ(bar.transform().position(), Vector3{});
	}

	TEST(PhysicsMotionIntegrationTest, SimultaneousRotationApproximationResolvesPenetrationInSameTick)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D a("first bar"), b("second bar");
		auto &ca = sparkle_test::collision::addPhysicalMesh(a, sparkle_test::collision::Box{});
		auto &cb = sparkle_test::collision::addPhysicalMesh(b, sparkle_test::collision::Box{});
		ca.bind(sparkle_test::collision::Box{{}, {0.2f, 2, 0.2f}});
		cb.bind(sparkle_test::collision::Box{{}, {0.2f, 2, 0.2f}});
		a.transform().place({-0.8f, 0, 0});
		b.transform().place({0.8f, 0, 0});
		auto &pa = a.addComponent<PhysicsComponent3D>();
		auto &pb = b.addComponent<PhysicsComponent3D>();
		pa.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		pb.setAngularVelocity({0, 0, -std::numbers::pi_v<float> / 2});
		engine.addEntity(&a);
		engine.addEntity(&b);
		ASSERT_NO_THROW(step(engine));
		EXPECT_NEAR(a.transform().eulerRotation().z, 90, 1e-4);
		EXPECT_NEAR(b.transform().eulerRotation().z, -90, 1e-4);
		EXPECT_EQ(pa.angularVelocity(), Vector3{});
		EXPECT_EQ(pb.angularVelocity(), Vector3{});
		const auto beforeA = a.transform().position();
		const auto beforeB = b.transform().position();
		pa.setVelocity({-1, 0, 0});
		pb.setVelocity({1, 0, 0});
		step(engine);
		EXPECT_NEAR(a.transform().position().x, beforeA.x - 1, 1e-4);
		EXPECT_NEAR(b.transform().position().x, beforeB.x + 1, 1e-4);
	}

	TEST(PhysicsMotionIntegrationTest, RotatedMeshPenetrationUsesGeometricNormal)
	{
		for (const float yaw : {0.0f, -45.0f, 30.0f, 90.0f})
		{
			SCOPED_TRACE(yaw);
			Simulation engine;
			auto &system = engine.addSystem<PhysicsSystem3D>();
			Entity3D body("overlapping box"), obstacle("rotated box");
			sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Box{{}, {1, 4, 4}});
			sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Box{{}, {1, 4, 4}});
			body.addComponent<PhysicsComponent3D>();
			body.transform().place({-0.75f, 0, 0});
			yawFixture(body, yaw);
			yawFixture(obstacle, yaw);
			engine.addEntity(&body);
			engine.addEntity(&obstacle);
			step(engine);
			const auto position = yawVector(body.transform().position(), -yaw);
			EXPECT_NEAR(position.x, -1, 1e-4);
			EXPECT_NEAR(position.y, 0, 1e-4);
			EXPECT_NEAR(position.z, 0, 1e-4);
			const auto resting = body.transform().position();
			step(engine);
			EXPECT_EQ(body.transform().position(), resting);
			EXPECT_EQ(system.statistics().penetrationCorrections, 0u);
		}
	}

	TEST(PhysicsMotionIntegrationTest, InitialOverlapAllowsSeparationAndTangent)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("overlapping body"), obstacle("obstacle");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Sphere{{}, 0.5f});
		sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Sphere{{}, 0.5f});
		body.transform().place({-0.75f, 0, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		engine.addEntity(&body);
		engine.addEntity(&obstacle);
		physics.setVelocity({-1, 1, 0});
		step(engine);
		EXPECT_EQ(body.transform().position(), Vector3(-2, 1, 0));
		EXPECT_EQ(physics.velocity(), Vector3(-1, 1, 0));
		body.transform().place({-0.75f, 0, 0});
		physics.setVelocity({1, 1, 0});
		step(engine);
		EXPECT_NEAR(body.transform().position().x, -1, 1e-5);
		EXPECT_NEAR(body.transform().position().y, 1, 1e-5);
		EXPECT_EQ(physics.velocity(), Vector3(0, 1, 0));
	}

	TEST(PhysicsMotionIntegrationTest, OverlappingRotatingBodiesCanMoveApart)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D a("a"), b("b"), independent("independent");
		sparkle_test::collision::addPhysicalMesh(a, sparkle_test::collision::Sphere{{}, 0.5f});
		sparkle_test::collision::addPhysicalMesh(b, sparkle_test::collision::Sphere{{}, 0.5f});
		a.transform().place({-0.3f, 0, 0});
		b.transform().place({0.3f, 0, 0});
		auto &pa = a.addComponent<PhysicsComponent3D>();
		auto &pb = b.addComponent<PhysicsComponent3D>();
		auto &pc = independent.addComponent<PhysicsComponent3D>();
		pa.setVelocity({-1, 0, 0});
		pb.setVelocity({1, 0, 0});
		pa.setAngularVelocity({0, 0, 1});
		pb.setAngularVelocity({0, 0, -1});
		pc.setVelocity({0, 0, 2});
		engine.addEntity(&a);
		engine.addEntity(&b);
		engine.addEntity(&independent);
		ASSERT_NO_THROW(step(engine));
		EXPECT_NEAR(a.transform().position().x, -1.5, 1e-5);
		EXPECT_NEAR(b.transform().position().x, 1.5, 1e-5);
		EXPECT_EQ(pa.angularVelocity(), Vector3{});
		EXPECT_EQ(pb.angularVelocity(), Vector3{});
		EXPECT_EQ(pa.velocity(), Vector3(-1, 0, 0));
		EXPECT_EQ(pb.velocity(), Vector3(1, 0, 0));
		EXPECT_EQ(independent.transform().position(), Vector3(0, 0, 2));
	}

	TEST(PhysicsMotionIntegrationTest, DetailedMeshCrossingDoesNotStopOutwardMotion)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D a("a"), b("b");
		const auto mesh = Geometry::Primitives::sphere({}, 0.5f);
		sparkle_test::collision::addPhysicalMesh(a, mesh);
		sparkle_test::collision::addPhysicalMesh(b, mesh);
		a.transform().place({-0.3f, 0, 0});
		b.transform().place({0.3f, 0, 0});
		auto &pa = a.addComponent<PhysicsComponent3D>();
		auto &pb = b.addComponent<PhysicsComponent3D>();
		pa.setVelocity({-1, 0, 0});
		pb.setVelocity({1, 0, 0});
		pa.setAngularVelocity({0, 0, 1});
		pb.setAngularVelocity({0, 0, -1});
		engine.addEntity(&a);
		engine.addEntity(&b);
		step(engine);
		EXPECT_NEAR(a.transform().position().x, -1.5, 1e-5);
		EXPECT_NEAR(b.transform().position().x, 1.5, 1e-5);
		EXPECT_EQ(pa.velocity(), Vector3(-1, 0, 0));
		EXPECT_EQ(pb.velocity(), Vector3(1, 0, 0));
		EXPECT_EQ(pa.angularVelocity(), Vector3{});
		EXPECT_EQ(pb.angularVelocity(), Vector3{});
	}

	TEST(PhysicsMotionIntegrationTest, WorldMotionUnderRotatedScaledParent)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D parent("parent"), body("body", &parent);
		parent.transform().place({3, 0, 0});
		parent.transform().rescale({2, 2, 2});
		parent.transform().setEulerRotation({0, 0, 90});
		body.transform().place({1, 0, 0});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setVelocity({2, 0, 0});
		physics.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		engine.addEntity(&parent);
		const auto start = body.transform().position(ReferenceFrame::World);
		step(engine);
		const auto end = body.transform().position(ReferenceFrame::World);
		EXPECT_NEAR(end.x, start.x + 2, 1e-4);
		EXPECT_NEAR(end.y, start.y, 1e-4);
		EXPECT_NEAR(std::abs(body.transform().rotation(ReferenceFrame::World).dot(Quaternion::fromEuler({0, 0, 180}))), 1, 1e-5);
	}

	TEST(PhysicsMotionIntegrationTest, TranslationUnderNonuniformParent)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D parent("parent"), body("body", &parent);
		parent.transform().rescale({2, 3, 4});
		body.transform().place({1, 1, 1});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setVelocity({2, 3, 4});
		engine.addEntity(&parent);
		step(engine);
		EXPECT_EQ(body.transform().position(ReferenceFrame::World), Vector3(4, 6, 8));
		EXPECT_EQ(body.transform().position(), Vector3(2, 2, 2));
		physics.setAngularVelocity({0, 0, 1});
		const auto before = body.transform().modelMatrix();
		EXPECT_THROW(step(engine), std::logic_error);
		EXPECT_EQ(body.transform().modelMatrix(), before);
	}

	TEST(PhysicsMotionIntegrationTest, PassiveChildColliderStopsMovingParent)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D parent("parent"), child("child", &parent), wall("wall");
		child.transform().place({1, 0, 0});
		sparkle_test::collision::addPhysicalMesh(child, sparkle_test::collision::Sphere{{}, 0.5f});
		wall.transform().place({4, 0, 0});
		sparkle_test::collision::addPhysicalMesh(wall, sparkle_test::collision::Sphere{{}, 0.5f});
		auto &physics = parent.addComponent<PhysicsComponent3D>();
		physics.setVelocity({10, 0, 0});
		engine.addEntity(&parent);
		engine.addEntity(&wall);
		step(engine);
		EXPECT_NEAR(parent.transform().position().x, 2, 1e-4);
		EXPECT_NEAR(child.transform().position(ReferenceFrame::World).x, 3, 1e-4);
		EXPECT_EQ(child.transform().position(), Vector3(1, 0, 0));
		EXPECT_EQ(physics.velocity(), Vector3{});
	}

	TEST(PhysicsMotionIntegrationTest, NestedPhysicalBodiesKeepIndependentWorldMotion)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D parent("parent"), child("moving child", &parent), stationary("stationary child", &parent);
		child.transform().place({2, 0, 0});
		stationary.transform().place({0, 3, 0});
		auto &pa = parent.addComponent<PhysicsComponent3D>();
		auto &pb = child.addComponent<PhysicsComponent3D>();
		stationary.addComponent<PhysicsComponent3D>();
		pa.setVelocity({1, 0, 0});
		pa.setAngularVelocity({0, 0, std::numbers::pi_v<float> / 2});
		pb.setVelocity({0, 1, 0});
		engine.addEntity(&parent);
		step(engine);
		EXPECT_EQ(system.statistics().activeBodies, 2u);
		const auto moving = child.transform().position(ReferenceFrame::World);
		const auto fixed = stationary.transform().position(ReferenceFrame::World);
		EXPECT_NEAR(moving.x, 2, 1e-4);
		EXPECT_NEAR(moving.y, 1, 1e-4);
		EXPECT_NEAR(fixed.x, 0, 1e-4);
		EXPECT_NEAR(fixed.y, 3, 1e-4);
		EXPECT_NEAR(std::abs(child.transform().rotation(ReferenceFrame::World).dot(Quaternion::identity())), 1, 1e-5);
	}

	TEST(PhysicsMotionIntegrationTest, CornerContactPreservesUnconstrainedAxis)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D body("body"), wallX("x wall"), wallY("y wall");
		sparkle_test::collision::addPhysicalMesh(body, sparkle_test::collision::Sphere{{}, 0.5f});
		body.transform().place({-2, -2, 0});
		sparkle_test::collision::addPhysicalMesh(wallX, sparkle_test::collision::Box{{}, {0.5f, 10, 10}});
		sparkle_test::collision::addPhysicalMesh(wallY, sparkle_test::collision::Box{{}, {10, 0.5f, 10}});
		auto &physics = body.addComponent<PhysicsComponent3D>();
		physics.setVelocity({3, 3, 1});
		engine.addEntity(&body);
		engine.addEntity(&wallX);
		engine.addEntity(&wallY);
		step(engine);
		EXPECT_NEAR(body.transform().position().x, -0.75, 1e-4);
		EXPECT_NEAR(body.transform().position().y, -0.75, 1e-4);
		EXPECT_NEAR(body.transform().position().z, 1, 1e-4);
		EXPECT_NEAR(physics.velocity().x, 0, 1e-5);
		EXPECT_NEAR(physics.velocity().y, 0, 1e-5);
		EXPECT_NEAR(physics.velocity().z, 1, 1e-5);
	}

	TEST(PhysicsMotionIntegrationTest, PickingMeshCanBeExcludedFromPhysicalMotion)
	{
		Simulation engine;
		engine.addSystem<PhysicsSystem3D>();
		Entity3D moving("moving"), obstacle("two meshes");
		auto &solid = sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Box{});
		auto &picking = sparkle_test::collision::addMesh(obstacle, sparkle_test::collision::Box{{-2.25f, 0, 0}});
		const auto physical = PhysicsComponent3D::PhysicsMask;
		const auto mouse = NamedMaskRegistry::groups().registerName("mouse-motion-test");
		solid.setGroupMask(physical);
		picking.setGroupMask(mouse);
		sparkle_test::collision::addPhysicalMesh(moving, sparkle_test::collision::Box{}).setGroupMask(physical | mouse);
		moving.transform().place({-4, 0, 0});
		moving.addComponent<PhysicsComponent3D>().setVelocity({6, 0, 0});
		engine.addEntity(&moving);
		engine.addEntity(&obstacle);

		const Geometry::Ray ray({-3, 0, 0}, {1, 0, 0}, 10);
		const auto hit = services(&engine)->raycast->cast(ray, {.groups = mouse});
		ASSERT_TRUE(hit);
		EXPECT_EQ(hit->participant.collider, &picking);
		step(engine);
		EXPECT_NEAR(moving.transform().position().x, -1, 1e-5);
		EXPECT_EQ(solid.contactCount(), 1u);
		EXPECT_EQ(picking.contactCount(), 0u);
	}

	TEST(PhysicsMotionIntegrationTest, TraversesUnmarkedCubeAndStopsAtPhysicalCube)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D moving("moving"), ignored("non-physical"), obstacle("physical");
		sparkle_test::collision::addPhysicalMesh(moving, sparkle_test::collision::Box{});
		auto &nonPhysical = sparkle_test::collision::addMesh(ignored, sparkle_test::collision::Box{});
		sparkle_test::collision::addPhysicalMesh(obstacle, sparkle_test::collision::Box{});
		ASSERT_TRUE(nonPhysical.hasGeometry());
		ASSERT_TRUE(nonPhysical.groupMask().none());
		moving.transform().place({-4, 0, 0});
		ignored.transform().place({-1, 0, 0});
		obstacle.transform().place({3, 0, 0});
		auto &physics = moving.addComponent<PhysicsComponent3D>();
		physics.setVelocity({5, 0, 0});
		engine.addEntity(&moving);
		engine.addEntity(&ignored);
		engine.addEntity(&obstacle);
		step(engine);
		EXPECT_NEAR(moving.transform().position().x, 1, 1e-5);
		EXPECT_EQ(physics.velocity(), Vector3(5, 0, 0));
		EXPECT_EQ(system.statistics().penetrationCorrections, 0u);
		step(engine);
		EXPECT_NEAR(moving.transform().position().x, 2, 1e-5);
		EXPECT_EQ(physics.velocity(), Vector3{});
		EXPECT_EQ(ignored.transform().position(), Vector3(-1, 0, 0));
		EXPECT_EQ(obstacle.transform().position(), Vector3(3, 0, 0));
		EXPECT_EQ(system.statistics().watchedColliders, 2u);
	}

	TEST(PhysicsMotionIntegrationTest, GroupEditReseedsExistingContactsAndUnsubscribes)
	{
		Simulation engine;
		auto &system = engine.addSystem<PhysicsSystem3D>();
		Entity3D moving("moving"), obstacle("obstacle");
		auto &a = sparkle_test::collision::addPhysicalMesh(moving, sparkle_test::collision::Box{});
		auto &b = sparkle_test::collision::addMesh(obstacle, sparkle_test::collision::Box{});
		moving.addComponent<PhysicsComponent3D>();
		moving.transform().place({-0.75f, 0, 0});
		engine.addEntity(&moving);
		engine.addEntity(&obstacle);
		ASSERT_EQ(a.contactCount(), 1u);
		step(engine);
		EXPECT_EQ(system.statistics().watchedColliders, 1u);
		EXPECT_EQ(system.statistics().penetrationIterations, 0u);
		EXPECT_EQ(moving.transform().position(), Vector3(-0.75f, 0, 0));
		b.setGroupMask(PhysicsComponent3D::PhysicsMask);
		step(engine);
		EXPECT_EQ(system.statistics().watchedColliders, 2u);
		EXPECT_NEAR(moving.transform().position().x, -1, 1e-5);
		b.setGroupMask({});
		moving.transform().place({-0.75f, 0, 0});
		step(engine);
		EXPECT_EQ(system.statistics().watchedColliders, 1u);
		EXPECT_EQ(system.statistics().penetrationIterations, 0u);
		EXPECT_EQ(moving.transform().position(), Vector3(-0.75f, 0, 0));
	}
}
