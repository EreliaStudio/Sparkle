#include "navigation/walking_graph.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

#include "exception.hpp"

namespace spk::Navigation
{
	namespace
	{
		std::atomic_uint64_t nextIdentity{1};

		[[nodiscard]] bool finite(const WalkingGraph::Vector &value)
		{
			return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
		}
	}

	WalkingGraph::WalkingGraph(std::shared_ptr<const Data> data) :
		_data(std::move(data))
	{
	}

	WalkingGraph::NodeId WalkingGraph::Builder::addNode(Node node)
	{
		if (!finite(node.position))
		{
			throw Exception("WalkingGraph node position must be finite");
		}
		const auto id = _data.nodeContainer.size();
		_data.nodeContainer.push_back(node);
		_data.edgeCollection.emplace_back();
		return id;
	}

	void WalkingGraph::Builder::addEdge(NodeId source, NodeId target, double cost)
	{
		if (source >= _data.nodeContainer.size() || target >= _data.nodeContainer.size() || source == target || !std::isfinite(cost) || cost <= 0.0)
		{
			throw Exception("WalkingGraph edge must have valid distinct endpoints and a finite positive cost");
		}
		_data.edgeCollection[source].push_back({target, cost});
	}

	void WalkingGraph::Builder::setCoverageComplete(bool complete) noexcept
	{
		_data.complete = complete;
	}

	WalkingGraph WalkingGraph::Builder::build() const
	{
		auto data = std::make_shared<Data>(_data);
		data->identity = nextIdentity.fetch_add(1, std::memory_order_relaxed);
		for (auto &edges : data->edgeCollection)
		{
			std::sort(edges.begin(), edges.end(), [](const Edge &a, const Edge &b) {
				return a.target == b.target ? a.cost < b.cost : a.target < b.target;
			});
			const auto duplicate = [](const Edge &a, const Edge &b) {
				return a.target == b.target;
			};
			edges.erase(std::unique(edges.begin(), edges.end(), duplicate), edges.end());
		}
		return WalkingGraph(std::move(data));
	}

	std::span<const WalkingGraph::Node> WalkingGraph::nodes() const noexcept
	{
		return _data ? std::span<const Node>(_data->nodeContainer) : std::span<const Node>{};
	}

	std::span<const WalkingGraph::Edge> WalkingGraph::edges(NodeId source) const noexcept
	{
		return _data && source < _data->edgeCollection.size() ? std::span<const Edge>(_data->edgeCollection[source]) : std::span<const Edge>{};
	}

	std::uint64_t WalkingGraph::identity() const noexcept
	{
		return _data ? _data->identity : 0;
	}

	bool WalkingGraph::coverageComplete() const noexcept
	{
		return _data && _data->complete;
	}

	std::optional<WalkingGraph::NodeId> WalkingGraph::nearest(const Vector &position, double maximumDistance) const
	{
		if (!finite(position) || !std::isfinite(maximumDistance) || maximumDistance < 0.0)
		{
			return std::nullopt;
		}
		std::optional<NodeId> best;
		for (NodeId index = 0; index < nodes().size(); ++index)
		{
			const auto delta = nodes()[index].position - position;
			const double distance = std::hypot(delta.x, delta.y, delta.z);
			if (distance <= maximumDistance && (!best || distance < maximumDistance))
			{
				best = index;
				maximumDistance = distance;
			}
		}
		return best;
	}

	WalkingGraph::Route WalkingGraph::route(NodeId start, NodeId goal) const
	{
		if (!_data || start >= nodes().size() || goal >= nodes().size())
		{
			return {};
		}
		const auto count = nodes().size();
		const auto infinity = std::numeric_limits<double>::infinity();
		std::vector<double> distance(count, infinity);
		std::vector<NodeId> predecessor(count, count);
		using Item = std::pair<double, NodeId>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
		distance[start] = 0.0;
		queue.emplace(0.0, start);
		while (!queue.empty())
		{
			const auto [cost, node] = queue.top();
			queue.pop();
			if (cost != distance[node])
			{
				continue;
			}
			if (node == goal)
			{
				Route result{Status::Complete, {}, cost, identity()};
				for (auto current = goal;; current = predecessor[current])
				{
					result.nodeContainer.push_back(current);
					if (current == start)
					{
						break;
					}
				}
				std::reverse(result.nodeContainer.begin(), result.nodeContainer.end());
				return result;
			}
			for (const auto &edge : edges(node))
			{
				const double next = cost + edge.cost;
				if (next < distance[edge.target])
				{
					distance[edge.target] = next;
					predecessor[edge.target] = node;
					queue.emplace(next, edge.target);
				}
			}
		}
		return {coverageComplete() ? Status::Unreachable : Status::IncompleteCoverage, {}, 0.0, identity()};
	}

	bool WalkingGraph::owns(const Route &route) const noexcept
	{
		return _data && route.graphIdentity == identity();
	}
}
