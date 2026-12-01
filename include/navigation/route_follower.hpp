#pragma once

#include <cstddef>
#include <limits>

#include "navigation/walking_graph.hpp"

namespace spk::Navigation
{
	// Generates walking intent only. Collision resolution, gravity and
	// committing transforms remain the responsibility of the character motor.
	class RouteFollower
	{
	public:
		using Vector = WalkingGraph::Vector;

		struct Config
		{
			double speed = 2.0;
			double horizontalTolerance = 0.05;
			double verticalTolerance = 0.1;
			std::size_t maximumStalledTicks = 120;
		};

		enum class Status
		{
			Idle,
			Following,
			WaitingForGround,
			Arrived,
			StaleRoute,
			InvalidInput,
			OffRoute,
			Blocked
		};

	private:
		WalkingGraph::Route _route;
		Config _config;
		Status _status = Status::Idle;
		std::size_t _next = 0;
		std::size_t _stalledTicks = 0;
		double _bestDistance = std::numeric_limits<double>::infinity();

	public:
		// The initial foot must be within tolerance of the first node.
		// Invalid or stale routes produce no movement.
		void setRoute(const WalkingGraph &graph, const WalkingGraph::Route &route, const Config &config);
		void clear() noexcept;
		[[nodiscard]] Status status() const noexcept;
		[[nodiscard]] std::size_t nextWaypoint() const noexcept;

		// Supply the current published graph each tick, not an archived
		// snapshot. Replacing the graph invalidates existing routes.
		[[nodiscard]] Vector update(const WalkingGraph &graph, const Vector &foot, bool grounded, double fixedDelta);
	};
}
