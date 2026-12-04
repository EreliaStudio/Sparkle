#pragma once

#include <chrono>
#include <cstddef>

#include "engine/constants.hpp"

namespace spk
{
	struct PageFailureLimits final
	{
		std::size_t minimumPages = EngineConstants::PageFailureMinimumPages;
		std::size_t minimumBytes = EngineConstants::PageFailureMinimumBytes;
		std::chrono::milliseconds window = EngineConstants::PageFailureWindow;
		std::size_t consecutiveFailures = EngineConstants::PageFailureConsecutiveFailures;

		[[nodiscard]] bool valid() const noexcept
		{
			return minimumPages != 0 && minimumBytes != 0 && window.count() > 0 && consecutiveFailures != 0;
		}
	};
}
