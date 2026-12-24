#pragma once

#include <chrono>
#include <cstddef>

#include "engine/network/constants.hpp"

namespace spk
{
	struct PageFailureLimits final
	{
		std::size_t minimumPages = ::spk::Network::Constants::PageFailureMinimumPages;
		std::size_t minimumBytes = ::spk::Network::Constants::PageFailureMinimumBytes;
		std::chrono::milliseconds window = ::spk::Network::Constants::PageFailureWindow;
		std::size_t consecutiveFailures = ::spk::Network::Constants::PageFailureConsecutiveFailures;

		[[nodiscard]] bool valid() const noexcept
		{
			return minimumPages != 0 && minimumBytes != 0 && window.count() > 0 && consecutiveFailures != 0;
		}
	};
}
