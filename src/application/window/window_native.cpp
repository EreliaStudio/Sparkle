#include "application/window/window.hpp"
#include "kernel/window/window.hpp"

#include <atomic>
#include <utility>

namespace spk
{
	struct Window::Native::Impl
	{
		WindowIdentifier windowID;
		std::atomic<LifeCycle> lifeCycle = LifeCycle::Pending;
		Kernel::Window window;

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

	Kernel::Window &Window::Native::window() noexcept
	{
		return _impl->window;
	}

	const Kernel::Window &Window::Native::window() const noexcept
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
