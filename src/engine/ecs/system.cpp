#include "engine/ecs/system.hpp"

#include "core/runtime/update_context.hpp"

namespace spk
{
	System::System(const std::string &name, Simulation *engine) :
		NameTrait(name)
	{
		activate();
		attach(engine);
	}

	System::System(Simulation *engine) :
		System("Unnamed system", engine)
	{
	}

	bool System::_canUpdate() const
	{
		return isActive();
	}

	void System::attach(Simulation *engine)
	{
		changeContext(engine);
	}

	Simulation *System::engine()
	{
		return context();
	}

	const Simulation *System::engine() const
	{
		return context();
	}
}
