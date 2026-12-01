#include "navigation/route_follower.hpp"

#include <algorithm>
#include <cmath>

namespace spk::Navigation
{
	void RouteFollower::clear() noexcept
	{
		_route = {};
		_status = Status::Idle;
		_next = 0;
		_stalledTicks = 0;
		_bestDistance = std::numeric_limits<double>::infinity();
	}

	RouteFollower::Status RouteFollower::status() const noexcept
	{
		return _status;
	}

	std::size_t RouteFollower::nextWaypoint() const noexcept
	{
		return _next;
	}

	void RouteFollower::setRoute(const WalkingGraph &graph, const WalkingGraph::Route &route, const Config &config)
	{
		clear();
		if (!graph.owns(route))
		{
			_status = Status::StaleRoute;
			return;
		}
		if (route.status != WalkingGraph::Status::Complete || route.nodeContainer.empty() || !std::isfinite(config.speed) || config.speed <= 0.0 || !std::isfinite(config.horizontalTolerance) || config.horizontalTolerance <= 0.0 || !std::isfinite(config.verticalTolerance) || config.verticalTolerance <= 0.0 || config.maximumStalledTicks == 0)
		{
			_status = Status::InvalidInput;
			return;
		}
		for (std::size_t index = 0; index < route.nodeContainer.size(); ++index)
		{
			const auto node = route.nodeContainer[index];
			if (node >= graph.nodes().size())
			{
				_status = Status::InvalidInput;
				return;
			}
			if (index != 0)
			{
				const auto edges = graph.edges(route.nodeContainer[index - 1]);
				if (std::none_of(edges.begin(), edges.end(), [node](const WalkingGraph::Edge &edge) {
						return edge.target == node;
					}))
				{
					_status = Status::InvalidInput;
					return;
				}
			}
		}
		_route = route;
		_config = config;
		_status = Status::Following;
	}

	RouteFollower::Vector RouteFollower::update(const WalkingGraph &graph, const Vector &foot, bool grounded, double fixedDelta)
	{
		if (_status != Status::Following && _status != Status::WaitingForGround)
		{
			return {};
		}
		if (!graph.owns(_route))
		{
			_status = Status::StaleRoute;
			return {};
		}
		if (!std::isfinite(foot.x) || !std::isfinite(foot.y) || !std::isfinite(foot.z) || !std::isfinite(fixedDelta) || fixedDelta <= 0.0)
		{
			_status = Status::InvalidInput;
			return {};
		}
		if (!grounded)
		{
			_status = Status::WaitingForGround;
			return {};
		}
		_status = Status::Following;
		while (_next < _route.nodeContainer.size())
		{
			const auto delta = graph.nodes()[_route.nodeContainer[_next]].position - foot;
			const double horizontal = std::hypot(delta.x, delta.z);
			const double distance = std::hypot(horizontal, delta.y);
			if (!std::isfinite(distance))
			{
				_status = Status::InvalidInput;
				return {};
			}
			if (horizontal <= _config.horizontalTolerance && std::abs(delta.y) <= _config.verticalTolerance)
			{
				++_next;
				_stalledTicks = 0;
				_bestDistance = std::numeric_limits<double>::infinity();
				continue;
			}
			if (_next == 0)
			{
				_status = Status::OffRoute;
				return {};
			}
			if (distance < _bestDistance - 1e-6)
			{
				_bestDistance = distance;
				_stalledTicks = 0;
			}
			else if (++_stalledTicks >= _config.maximumStalledTicks)
			{
				_status = Status::Blocked;
				return {};
			}
			if (horizontal == 0.0)
			{
				return {};
			}
			const double speed = std::min(_config.speed, horizontal / fixedDelta);
			return {delta.x / horizontal * speed, 0.0, delta.z / horizontal * speed};
		}
		_status = Status::Arrived;
		return {};
	}
}
