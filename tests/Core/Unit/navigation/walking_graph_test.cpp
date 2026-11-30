#include <gtest/gtest.h>

#include "navigation/walking_graph.hpp"

TEST(WalkingGraphTest, DirectedWeightedRoutesPreserveStackedFloors)
{
	using Graph = spk::Navigation::WalkingGraph;
	Graph::Builder builder;
	const auto lower = builder.addNode({{0, 0, 0}, 1});
	const auto upper = builder.addNode({{0, 3, 0}, 1});
	const auto middle = builder.addNode({{1, 0, 0}, 1});
	const auto goal = builder.addNode({{2, 0, 0}, 1});
	builder.addEdge(lower, goal, 10.0);
	builder.addEdge(lower, middle, 1.0);
	builder.addEdge(middle, goal, 1.0);
	const auto graph = builder.build();
	EXPECT_EQ(graph.nearest({0, 2.9, 0}, 1.0), upper);
	const auto route = graph.route(lower, goal);
	EXPECT_EQ(route.status, Graph::Status::Complete);
	EXPECT_EQ(route.nodeContainer, (std::vector<Graph::NodeId>{lower, middle, goal}));
	EXPECT_EQ(route.cost, 2.0);
	EXPECT_TRUE(graph.owns(route));
	EXPECT_EQ(graph.route(upper, lower).status, Graph::Status::Unreachable);
	EXPECT_EQ(graph.route(goal, lower).status, Graph::Status::Unreachable);
	EXPECT_FALSE(builder.build().owns(route));
}

TEST(WalkingGraphTest, IncompleteGraphDoesNotCertifyUnreachable)
{
	using Graph = spk::Navigation::WalkingGraph;
	Graph::Builder builder;
	const auto a = builder.addNode({{0, 0, 0}, 1});
	const auto b = builder.addNode({{1, 0, 0}, 1});
	builder.setCoverageComplete(false);
	const auto graph = builder.build();
	EXPECT_EQ(graph.route(a, b).status, Graph::Status::IncompleteCoverage);
	EXPECT_EQ(graph.route(a, a).status, Graph::Status::Complete);
	EXPECT_EQ(graph.route(a, 100).status, Graph::Status::InvalidInput);
}
