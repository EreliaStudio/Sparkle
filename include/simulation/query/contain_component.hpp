#pragma once

#include "simulation/query/contain_attachment.hpp"

namespace spk
{
	template <typename TComponent>
		requires std::derived_from<TComponent, Component>
	using ContainComponent = ContainAttachment<TComponent, Component>;
}
