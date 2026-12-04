#pragma once

#include <chrono>
#include <cstddef>

namespace spk::World
{
	struct Constants
	{
		static constexpr std::size_t WorldStreamingMaxInFlight = 4;
		static constexpr auto WorldStreamingTimeout = std::chrono::seconds(10);
		static constexpr auto WorldStreamingRetryDelay = std::chrono::milliseconds(500);
	};
}
