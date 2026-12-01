#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

#include "engine/component3d.hpp"
#include "motion/character_motor.hpp"
#include "navigation/route_follower.hpp"

namespace spk
{
	class CharacterMovementSystem;

	class CharacterController final : public Component3D,
									  public Registry<CharacterController, EngineHeadless *>::Object
	{
	private:
		friend class CharacterMovementSystem;
		inline static std::atomic_uint64_t _nextSerial{1};
		const std::uint64_t _serial = _nextSerial.fetch_add(1, std::memory_order_relaxed);
		CharacterMotor::Config _config;
		CharacterMotor::Intent _intent;
		CharacterMotor::State _state;
		CharacterMotor::Result _lastResult;
		std::optional<Vector3> _teleport;
		Navigation::WalkingGraph _navigationGraph;
		Navigation::RouteFollower _routeFollower;

	public:
		explicit CharacterController(const std::string &name = "Character controller") :
			Component3D(name)
		{
		}

		[[nodiscard]] const CharacterMotor::Config &config() const noexcept
		{
			return _config;
		}

		void setConfig(const CharacterMotor::Config &config)
		{
			_config = config;
		}

		[[nodiscard]] const CharacterMotor::State &state() const noexcept
		{
			return _state;
		}

		[[nodiscard]] const CharacterMotor::Result &lastResult() const noexcept
		{
			return _lastResult;
		}

		void setDesiredVelocity(const Geometry::Vector &velocity)
		{
			_routeFollower.clear();
			_intent.planarVelocity = velocity;
		}

		// Publish a replacement graph (or an empty graph on invalidation).
		// An existing route will stop on the next fixed tick if stale.
		void setNavigationGraph(const Navigation::WalkingGraph &graph)
		{
			_navigationGraph = graph;
		}

		void followRoute(const Navigation::WalkingGraph &graph, const Navigation::WalkingGraph::Route &route, const Navigation::RouteFollower::Config &config = {})
		{
			_navigationGraph = graph;
			_intent = {};
			_routeFollower.setRoute(graph, route, config);
		}

		[[nodiscard]] Navigation::RouteFollower::Status navigationStatus() const noexcept
		{
			return _routeFollower.status();
		}

		void requestJump() noexcept
		{
			_routeFollower.clear();
			_intent.jump = true;
		}

		// Owner-thread request, consumed by the next fixed tick. A failed
		// validation preserves the current transform and motor state.
		void requestTeleport(const Vector3 &position)
		{
			_routeFollower.clear();
			_teleport = position;
		}
	};
}
