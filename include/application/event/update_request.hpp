#pragma once

#include <memory>
#include <variant>

#include "application/window.hpp"
#include "container/thread_safe_slot.hpp"
#include "gpu/rendering/render_snapshot.hpp"
#include "threading/task.hpp"
#include "type/color.hpp"

namespace spk
{
	struct StateRegistrationRequest
	{
		WindowIdentifier windowIdentifier;
		spk::Color backgroundColor;
		std::shared_ptr<Window::State> state;
		spk::ThreadSafeSlot<spk::RenderSnapshot>::Producer renderSnapshotProducer;
		std::shared_ptr<std::atomic_bool> isRequested;
		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
	};

	struct StateDeletionRequest
	{
		WindowIdentifier windowIdentifier;
		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
	};

	using UpdateRequest = std::variant<
		StateRegistrationRequest,
		StateDeletionRequest>;
}