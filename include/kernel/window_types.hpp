#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <variant>

#include "core/math/vector2.hpp"

namespace spk
{
	using WindowIdentifier = std::string;

	enum class WindowLifeCycle
	{
		Pending,
		Ready,
		Releasing,
		Released
	};
}

namespace spk::Kernel::Event
{
	enum class MouseButton : std::uint8_t
	{
		Left,
		Right,
		Middle
	};

	enum class Result : std::uint8_t
	{
		Handled,
		Default
	};

	struct WindowResized
	{
		std::uint32_t width = 0;
		std::uint32_t height = 0;
	};

	struct WindowMoved
	{
	};

	struct WindowFocusGained
	{
	};

	struct WindowFocusLost
	{
	};

	struct WindowCloseRequested
	{
	};

	struct MouseEntered
	{
	};

	struct MouseLeft
	{
	};

	struct MouseMoved
	{
		spk::Vector2Int position{};
	};

	struct MouseWheelScrolled
	{
		spk::Vector2 value{};
	};

	struct MouseButtonPressed
	{
		MouseButton button = MouseButton::Left;
	};

	struct MouseButtonReleased
	{
		MouseButton button = MouseButton::Left;
	};

	struct MouseButtonDoubleClicked
	{
		MouseButton button = MouseButton::Left;
	};

	struct KeyPressed
	{
		std::uint32_t key = 0;
	};

	struct KeyReleased
	{
		std::uint32_t key = 0;
	};

	struct TextInput
	{
		char32_t glyph = U'\0';
	};

	using Event = std::variant<
		WindowResized,
		WindowMoved,
		WindowFocusGained,
		WindowFocusLost,
		WindowCloseRequested,
		MouseEntered,
		MouseLeft,
		MouseMoved,
		MouseWheelScrolled,
		MouseButtonPressed,
		MouseButtonReleased,
		MouseButtonDoubleClicked,
		KeyPressed,
		KeyReleased,
		TextInput>;

	using Handler = std::function<Result(const Event &)>;
}
