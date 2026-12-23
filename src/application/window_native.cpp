#include "application/window.hpp"
#include "platform/window.hpp"

#include <atomic>
#include <utility>

namespace spk
{
	struct Window::Native::Impl
	{
		WindowIdentifier windowID;
		std::atomic<LifeCycle> lifeCycle = LifeCycle::Pending;
		Platform::Window window;

		explicit Impl(WindowIdentifier windowID) :
			windowID(std::move(windowID))
		{
		}
	};

	Window::Native::Native(const WindowIdentifier &windowID) :
		_impl(std::make_unique<Impl>(windowID))
	{
	}
	Window::Native::~Native() = default;

	WindowLifeCycle Window::Native::lifeCycle() const noexcept
	{
		return _impl->lifeCycle.load();
	}

	Platform::Window &Window::Native::window() noexcept
	{
		return _impl->window;
	}

	const Platform::Window &Window::Native::window() const noexcept
	{
		return _impl->window;
	}

	void Window::Native::markReady() noexcept
	{
		_impl->lifeCycle = LifeCycle::Ready;
	}

	void Window::Native::beginRelease() noexcept
	{
		_impl->lifeCycle = LifeCycle::Releasing;
	}

	void Window::Native::markReleased() noexcept
	{
		_impl->lifeCycle = LifeCycle::Released;
	}
}
