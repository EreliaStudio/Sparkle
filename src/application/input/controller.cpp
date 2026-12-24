#include "application/input/controller.hpp"

namespace spk
{
	Controller::Controller()
	{
		buttons.fill(InputState::Up);
	}

	InputState &Controller::operator[](Button button)
	{
		return buttons.at(static_cast<std::size_t>(button));
	}

	const InputState &Controller::operator[](Button button) const
	{
		return buttons.at(static_cast<std::size_t>(button));
	}

	float &Controller::operator[](Trigger trigger)
	{
		return triggers.at(static_cast<std::size_t>(trigger));
	}

	const float &Controller::operator[](Trigger trigger) const
	{
		return triggers.at(static_cast<std::size_t>(trigger));
	}
}
