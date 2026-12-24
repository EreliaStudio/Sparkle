#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "application/input/input_state.hpp"
#include "core/math/vector2.hpp"

namespace spk
{
	struct Controller
	{
		enum class Button : std::uint8_t
		{
			A,
			B,
			X,
			Y,
			Back,
			Guide,
			Start,
			LeftStick,
			RightStick,
			LeftBumper,
			RightBumper,
			DpadUp,
			DpadDown,
			DpadLeft,
			DpadRight
		};

		enum class Trigger : std::uint8_t
		{
			Left,
			Right
		};

		static constexpr std::size_t NbButton = 15;
		static constexpr std::size_t NbTrigger = 2;

		std::array<InputState, NbButton> buttons{};
		std::array<float, NbTrigger> triggers{};
		spk::Vector2 leftStick{0.0f, 0.0f};
		spk::Vector2 rightStick{0.0f, 0.0f};

		Controller();

		InputState &operator[](Button button);
		[[nodiscard]] const InputState &operator[](Button button) const;

		float &operator[](Trigger trigger);
		[[nodiscard]] const float &operator[](Trigger trigger) const;
	};
}
