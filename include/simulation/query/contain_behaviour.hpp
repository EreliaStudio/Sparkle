#pragma once

#include "simulation/query/contain_attachment.hpp"

namespace spk
{
	template <typename TBehaviour>
		requires std::derived_from<TBehaviour, Behaviour>
	using ContainBehaviour = ContainAttachment<TBehaviour, Behaviour>;
}
