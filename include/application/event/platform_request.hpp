#pragma once

#include <memory>
#include <variant>

#include "application/window/window.hpp"
#include "core/threading/task.hpp"

namespace spk
{
	struct NativeRegistrationRequest
	{
		WindowIdentifier windowIdentifier;
		Window::Configuration configuration;
		std::shared_ptr<Window::Native> native;
		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
	};

	struct NativeDeletionRequest
	{
		WindowIdentifier windowIdentifier;
		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
	};

	struct MousePositionRequest
	{
		WindowIdentifier windowIdentifier;
		spk::Vector2Int position;
		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
	};

	using PlatformRequest = std::variant<NativeRegistrationRequest, NativeDeletionRequest, MousePositionRequest>;
}
