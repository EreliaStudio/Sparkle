#pragma once

#include "platform/input/controller.hpp"
#include "platform/input/keyboard.hpp"
#include "platform/input/mouse.hpp"

namespace spk
{
	struct Keyboard;
	struct Mouse;
	struct Controller;

	struct DeviceContext
	{
		const Keyboard &keyboard;
		const Mouse &mouse;
		const Controller &controller;
	};
}
