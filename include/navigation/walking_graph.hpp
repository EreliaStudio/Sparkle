#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "math/vector3.hpp"

namespace spk::Navigation
{
	// Immutable, directed multi-level graph. Node positions are standing
	// capsule foot positions, not necessarily integer terrain elevations.
	class WalkingGraph
	{
	public:
		using Vector = TVector3<double>;
		using NodeId = std::size_t;

		struct Node
		{
			Vector position;
			std::uint64_t geometryRevision = 0;
		};

		struct Edge
		{
			NodeId target;
			double cost;
		};

		enum class Status
		{
			Complete,
			Unreachable,
			IncompleteCoverage,
			InvalidInput
		};

		struct Route
		{
			Status status = Status::InvalidInput;
			std::vector<NodeId> nodeContainer;
			double cost = 0.0;
			std::uint64_t graphIdentity = 0;
		};

	private:
		struct Data
		{
			std::vector<Node> nodeContainer;
			std::vector<std::vector<Edge>> edgeCollection;
			bool complete = true;
			std::uint64_t identity = 0;
		};
		std::shared_ptr<const Data> _data;
		explicit WalkingGraph(std::shared_ptr<const Data> data);

	public:
		WalkingGraph() = default;

		class Builder
		{
		private:
			Data _data;

		public:
			[[nodiscard]] NodeId addNode(Node node);
			void addEdge(NodeId source, NodeId target, double cost);
			void setCoverageComplete(bool complete) noexcept;
			[[nodiscard]] WalkingGraph build() const;
		};

		[[nodiscard]] std::span<const Node> nodes() const noexcept;
		[[nodiscard]] std::span<const Edge> edges(NodeId source) const noexcept;
		[[nodiscard]] std::uint64_t identity() const noexcept;
		[[nodiscard]] bool coverageComplete() const noexcept;
		[[nodiscard]] std::optional<NodeId> nearest(const Vector &position, double maximumDistance) const;
		[[nodiscard]] Route route(NodeId start, NodeId goal) const;
		[[nodiscard]] bool owns(const Route &route) const noexcept;
	};
}
