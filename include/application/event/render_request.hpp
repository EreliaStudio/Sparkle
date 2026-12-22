#pragma once

#include <memory>
#include <variant>

#include "application/window/window.hpp"
#include "core/container/thread_safe_slot.hpp"
#include "gpu/rendering/render_snapshot.hpp"
#include "core/threading/task.hpp"

namespace spk
{
	struct SurfaceRegistrationRequest
	{
		WindowIdentifier windowIdentifier;
		std::shared_ptr<WindowSurface> surface;
		spk::ThreadSafeSlot<spk::RenderSnapshot>::Consumer renderSnapshotConsumer;
		std::shared_ptr<std::atomic_bool> isRequested;
		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
	};

	struct SurfaceCreationRequest
	{
		WindowIdentifier windowIdentifier;
		std::weak_ptr<Window::Native> native;
		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
	};

	struct SurfaceResizeRequest
	{
		WindowIdentifier windowIdentifier;
		spk::Vector2UInt newSize;
		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
	};

	struct SurfaceDeletionRequest
	{
		WindowIdentifier windowIdentifier;

		std::shared_ptr<Task<void>> task = std::make_shared<Task<void>>();
		std::shared_ptr<Task<void>> nativeDeletionTask = std::make_shared<Task<void>>();
	};

	using RenderRequest = std::variant<
		SurfaceRegistrationRequest,
		SurfaceCreationRequest,
		SurfaceResizeRequest,
		SurfaceDeletionRequest>;
}