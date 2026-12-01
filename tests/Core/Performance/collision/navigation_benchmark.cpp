#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <vector>

#include "navigation/route_follower.hpp"

TEST(CollisionBenchmark, WalkingGraphRouteAndFollowerScaling)
{
	using Graph = spk::Navigation::WalkingGraph;
	using Follower = spk::Navigation::RouteFollower;
	using Clock = std::chrono::steady_clock;
	for (const std::size_t width : {32u, 100u, 224u})
	{
		Graph::Builder builder;
		for (std::size_t z = 0; z < width; ++z)
		{
			for (std::size_t x = 0; x < width; ++x)
			{
				(void)builder.addNode({{static_cast<double>(x), 0, static_cast<double>(z)}, 1});
			}
		}
		for (std::size_t z = 0; z < width; ++z)
		{
			for (std::size_t x = 0; x < width; ++x)
			{
				const auto node = z * width + x;
				if (x + 1 < width)
				{
					builder.addEdge(node, node + 1, 1);
					builder.addEdge(node + 1, node, 1);
				}
				if (z + 1 < width)
				{
					builder.addEdge(node, node + width, 1);
					builder.addEdge(node + width, node, 1);
				}
			}
		}
		auto start = Clock::now();
		const auto graph = builder.build();
		const auto buildTime = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
		std::vector<double> samples;
		for (int iteration = 0; iteration < 16; ++iteration)
		{
			start = Clock::now();
			const auto route = graph.route(0, width * width - 1);
			samples.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
			ASSERT_EQ(route.status, Graph::Status::Complete);
			EXPECT_EQ(route.cost, static_cast<double>(2 * (width - 1)));
			Follower follower;
			follower.setRoute(graph, route, {});
			EXPECT_EQ(follower.status(), Follower::Status::Following);
			const auto velocity = follower.update(graph, graph.nodes().front().position, true, 1.0 / 60.0);
			EXPECT_NEAR(velocity.length(), 2.0, 1e-12);
		}
		std::sort(samples.begin(), samples.end());
		std::cout << "navigation_nodes=" << width * width << " build_us=" << buildTime << " route_p50_us=" << samples[samples.size() / 2] << " route_p95_us=" << samples[(samples.size() - 1) * 95 / 100] << '\n';
	}
}
