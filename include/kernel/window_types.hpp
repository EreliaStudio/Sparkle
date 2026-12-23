#pragma once

#include <string>

namespace spk
{
	using WindowIdentifier = std::string;

	enum class WindowLifeCycle
	{
		Pending,
		Ready,
		Releasing,
		Released
	};
}
