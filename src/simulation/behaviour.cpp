#include "simulation/behaviour.hpp"

#include "runtime/update_context.hpp"
#include "simulation/entity.hpp"

namespace spk
{
	Behaviour::Behaviour(const std::string &name, Entity *owner) :
		EntityAttachment(name, owner)
	{
	}

	Behaviour::Behaviour(Entity *owner) :
		Behaviour("Unnamed behaviour", owner)
	{
	}

	bool Behaviour::_canUpdate() const
	{
		return isEffectivelyActive();
	}
}
