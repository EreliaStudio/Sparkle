#pragma once

#include <cstdint>

#include "math/vector2.hpp"
#include "platform/input/keyboard.hpp"
#include "platform/input/mouse.hpp"

namespace spk::Platform
{
	enum class WindowEventType : std::uint8_t
	{
		Resized,
		Moved,
		FocusGained,
		FocusLost,
		MouseEntered,
		MouseLeft,
		MouseMoved,
		MouseWheelScrolled,
		MouseButtonPressed,
		MouseButtonReleased,
		MouseButtonDoubleClicked,
		KeyPressed,
		KeyReleased,
		TextInput
	};

	struct WindowEvent
	{
		WindowEventType type{};
		spk::Vector2UInt size{};
		spk::Vector2Int position{};
		spk::Vector2 wheel{};
		spk::Keyboard::Key key{spk::Keyboard::Unknown};
		spk::Mouse::Button button{spk::Mouse::Left};
		char32_t glyph{U'\0'};
	};
}
