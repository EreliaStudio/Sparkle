#pragma once

#include "application/input/keyboard.hpp"
#include "application/input/mouse.hpp"

namespace spk
{
	struct Keyboard;
	struct Mouse;

	struct DeviceContext
	{
		const Keyboard &keyboard;
		const Mouse &mouse;
	};
}
