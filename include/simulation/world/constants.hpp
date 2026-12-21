#pragma once

#include <chrono>
#include <cstddef>

namespace spk::World
{
	struct Constants
	{
		static constexpr std::size_t StreamingMaxInFlight = 4;
		static constexpr auto StreamingTimeout = std::chrono::seconds(10);
		static constexpr auto StreamingRetryDelay = std::chrono::milliseconds(500);
	};
}
