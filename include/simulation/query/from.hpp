#pragma once

#include "simulation/query/union.hpp"

namespace spk
{
	template <typename TType, typename TContext>
		requires Hashable<TContext>
	using From = Union<TType, TContext>;
}
