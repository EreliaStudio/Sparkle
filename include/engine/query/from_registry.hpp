#pragma once

#include "engine/query/union.hpp"
#include "engine/registry.hpp"

namespace spk
{
	class EngineHeadless;

	template <typename TType>
	class FromRegistry final : public Union<TType, EngineHeadless *>
	{
	public:
		FromRegistry() :
			Union<TType, EngineHeadless *>(Registry<TType, EngineHeadless *>::instance())
		{
		}
	};
}
