#pragma once

#include "application/input/controller.hpp"
#include "application/input/keyboard.hpp"
#include "application/input/mouse.hpp"

namespace spk
{
	struct Controller;
	struct Keyboard;
	struct Mouse;

	struct DeviceContext
	{
		const Keyboard &keyboard;
		const Mouse &mouse;
		const Controller &controller;
	};
}
