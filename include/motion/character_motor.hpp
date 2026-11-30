#pragma once

#include <cstddef>

#include "collision/collision_system.hpp"

namespace spk
{
	// Pure motor: consumes one immutable scene and produces a proposed motion.
	// Applying a proposal to an entity is a separate owner-thread responsibility.
	class CharacterMotor
	{
	public:
		struct Config
		{
			double gravity = 9.81;
			double jumpSpeed = 5.0;
			double stepHeight = 0.3;
			double groundSnap = 0.15;
			double minimumGroundNormalY = 0.7071067811865476;
			double skin = 1e-4;
			double maximumRecovery = 0.1;
			std::size_t slideIterations = 5;
		};

		struct Intent
		{
			Geometry::Vector planarVelocity{};
			bool jump = false;
		};

		struct State
		{
			double verticalVelocity = 0.0;
			bool grounded = false;
		};

		enum class Status
		{
			Complete,
			InvalidInput,
			InitialOverlap,
			IncompleteCoverage,
			Indeterminate
		};

		struct Result
		{
			Status status = Status::Indeterminate;
			Geometry::Vector displacement{};
			State state{};
			bool blocked = false;
			bool stepped = false;
			bool recovered = false;
		};

		[[nodiscard]] static Result step(
			const CollisionSystem::View &scene,
			const Geometry::Capsule &capsule,
			const Config &config,
			const Intent &intent,
			const State &state,
			double fixedDeltaSeconds,
			CollisionSystem::Filter filter = {});

		// Destination validation only, not a certificate for a path to it.
		[[nodiscard]] static Status validatePose(
			const CollisionSystem::View &scene,
			const Geometry::Capsule &capsule,
			CollisionSystem::Filter filter = {});
	};
}
