#include <chrono>

#include <gtest/gtest.h>

#include "core/runtime/update_context.hpp"

TEST(UpdateContextTest, CarriesTimingAndDefaultProfiler)
{
	spk::UpdateContext context{};
	EXPECT_EQ(context.time, std::chrono::steady_clock::duration::zero());
	EXPECT_EQ(context.deltaTime, std::chrono::steady_clock::duration::zero());
	EXPECT_EQ(&context.profiler, &spk::Profiler::defaultProfiler());

	context.time = std::chrono::milliseconds{100};
	context.deltaTime = std::chrono::milliseconds{16};
	EXPECT_EQ(context.time, std::chrono::milliseconds{100});
	EXPECT_EQ(context.deltaTime, std::chrono::milliseconds{16});
}
