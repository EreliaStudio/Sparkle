#pragma once

#include "simulation/query/union.hpp"
#include "simulation/registry.hpp"

namespace spk
{
	class Simulation;

	template <typename TType>
	class FromRegistry final : public Union<TType, Simulation *>
	{
	public:
		FromRegistry() :
			Union<TType, Simulation *>(Registry<TType, Simulation *>::instance())
		{
		}
	};
}
