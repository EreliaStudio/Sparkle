#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <limits>
#include <random>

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

TEST(WalkingGraphTest, SeededDirectedGraphsAgreeWithAllPairsReference)
{
	using Graph = spk::Navigation::WalkingGraph;
	constexpr std::size_t count = 24;
	const double infinity = std::numeric_limits<double>::infinity();
	std::mt19937 random(0x5a17u);
	for (int trial = 0; trial < 8; ++trial)
	{
		Graph::Builder builder;
		std::array<std::array<double, count>, count> reference{};
		for (std::size_t i = 0; i < count; ++i)
		{
			(void)builder.addNode({{static_cast<double>(i % 6), static_cast<double>(i / 6), 0}, 1});
			reference[i].fill(infinity);
			reference[i][i] = 0.0;
		}
		for (std::size_t i = 0; i < count; ++i)
		{
			for (std::size_t j = 0; j < count; ++j)
			{
				if (i != j && random() % 5 == 0)
				{
					const double cost = static_cast<double>(1 + random() % 20);
					builder.addEdge(i, j, cost);
					reference[i][j] = cost;
				}
			}
		}
		for (std::size_t k = 0; k < count; ++k)
		{
			for (std::size_t i = 0; i < count; ++i)
			{
				for (std::size_t j = 0; j < count; ++j)
				{
					reference[i][j] = std::min(reference[i][j], reference[i][k] + reference[k][j]);
				}
			}
		}
		const auto graph = builder.build();
		for (std::size_t i = 0; i < count; ++i)
		{
			for (std::size_t j = 0; j < count; ++j)
			{
				const auto route = graph.route(i, j);
				if (reference[i][j] == infinity)
				{
					EXPECT_EQ(route.status, Graph::Status::Unreachable);
					continue;
				}
				ASSERT_EQ(route.status, Graph::Status::Complete);
				ASSERT_FALSE(route.nodeContainer.empty());
				EXPECT_EQ(route.nodeContainer.front(), i);
				EXPECT_EQ(route.nodeContainer.back(), j);
				EXPECT_EQ(route.cost, reference[i][j]);
				double cost = 0.0;
				for (std::size_t n = 1; n < route.nodeContainer.size(); ++n)
				{
					const auto edges = graph.edges(route.nodeContainer[n - 1]);
					const auto target = route.nodeContainer[n];
					const auto edge = std::find_if(edges.begin(), edges.end(), [target](const Graph::Edge &candidate) {
						return candidate.target == target;
					});
					ASSERT_NE(edge, edges.end());
					cost += edge->cost;
				}
				EXPECT_EQ(route.cost, cost);
			}
		}
	}
}
