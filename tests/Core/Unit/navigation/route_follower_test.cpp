#include <gtest/gtest.h>

#include "navigation/route_follower.hpp"

namespace
{
	using Graph = spk::Navigation::WalkingGraph;
	using Follower = spk::Navigation::RouteFollower;

	Graph::Builder makeBuilder()
	{
		Graph::Builder builder;
		const auto start = builder.addNode({{0, 0, 0}, 1});
		const auto middle = builder.addNode({{1, 0, 0}, 1});
		const auto goal = builder.addNode({{1, 0, 1}, 1});
		builder.addEdge(start, middle, 1.0);
		builder.addEdge(middle, goal, 1.0);
		return builder;
	}
}

TEST(RouteFollowerTest, FollowsDirectedWaypointsWithoutOvershoot)
{
	const auto graph = makeBuilder().build();
	Follower follower;
	follower.setRoute(graph, graph.route(0, 2), {});
	EXPECT_EQ(follower.update(graph, {0, 0, 0}, true, 1.0), Graph::Vector(1, 0, 0));
	EXPECT_EQ(follower.nextWaypoint(), 1u);
	EXPECT_EQ(follower.update(graph, {1, 0, 0}, true, 1.0), Graph::Vector(0, 0, 1));
	EXPECT_EQ(follower.update(graph, {1, 0, 1}, true, 1.0), Graph::Vector{});
	EXPECT_EQ(follower.status(), Follower::Status::Arrived);
}

TEST(RouteFollowerTest, RejectsStaleAndForgedRoutes)
{
	const auto builder = makeBuilder();
	const auto graph = builder.build();
	Follower follower;
	auto route = graph.route(0, 2);
	follower.setRoute(graph, route, {});
	EXPECT_EQ(follower.update(builder.build(), {0, 0, 0}, true, 0.1), Graph::Vector{});
	EXPECT_EQ(follower.status(), Follower::Status::StaleRoute);
	route.nodeContainer = {0, 2};
	follower.setRoute(graph, route, {});
	EXPECT_EQ(follower.status(), Follower::Status::InvalidInput);
	route.nodeContainer = {0, 100};
	follower.setRoute(graph, route, {});
	EXPECT_EQ(follower.status(), Follower::Status::InvalidInput);
}

TEST(RouteFollowerTest, DoesNotConfuseStackedFloorsOrSteerInAir)
{
	const auto graph = makeBuilder().build();
	Follower follower;
	follower.setRoute(graph, graph.route(0, 2), {});
	EXPECT_EQ(follower.update(graph, {0, 2, 0}, false, 0.1), Graph::Vector{});
	EXPECT_EQ(follower.status(), Follower::Status::WaitingForGround);
	EXPECT_EQ(follower.update(graph, {0, 2, 0}, true, 0.1), Graph::Vector{});
	EXPECT_EQ(follower.status(), Follower::Status::OffRoute);
}

TEST(RouteFollowerTest, StopsWhenProgressIsBlocked)
{
	const auto graph = makeBuilder().build();
	Follower follower;
	Follower::Config config;
	config.maximumStalledTicks = 2;
	follower.setRoute(graph, graph.route(0, 2), config);
	EXPECT_GT(follower.update(graph, {}, true, 0.1).x, 0.0);
	EXPECT_GT(follower.update(graph, {}, true, 0.1).x, 0.0);
	EXPECT_EQ(follower.update(graph, {}, true, 0.1), Graph::Vector{});
	EXPECT_EQ(follower.status(), Follower::Status::Blocked);
	follower.clear();
	EXPECT_EQ(follower.status(), Follower::Status::Idle);
}

TEST(RouteFollowerTest, RejectsInvalidTimeAndConfiguration)
{
	const auto graph = makeBuilder().build();
	Follower follower;
	Follower::Config config;
	config.speed = 0.0;
	follower.setRoute(graph, graph.route(0, 2), config);
	EXPECT_EQ(follower.status(), Follower::Status::InvalidInput);
	follower.setRoute(graph, graph.route(0, 2), {});
	EXPECT_EQ(follower.update(graph, {}, true, 0.0), Graph::Vector{});
	EXPECT_EQ(follower.status(), Follower::Status::InvalidInput);
}
