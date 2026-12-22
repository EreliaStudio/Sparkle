#include "application/window/window.hpp"

#include <utility>

#include "application/widget/widget.hpp"
#include "gpu/rendering/window_surface.hpp"

namespace spk
{
	Window::Window(std::shared_ptr<Native> native, std::shared_ptr<State> state, std::shared_ptr<WindowSurface> surface) :
		_native(std::move(native)),
		_state(std::move(state)),
		_surface(std::move(surface))
	{
		_surface->setProfiler(&_state->profiler());
	}

	bool Window::isClosing() const noexcept
	{
		if (isClosed())
		{
			return false;
		}

		const auto hasStartedRelease = [](LifeCycle lifeCycle) {
			return lifeCycle == LifeCycle::Releasing || lifeCycle == LifeCycle::Released;
		};
		return hasStartedRelease(_native->lifeCycle()) || hasStartedRelease(_state->lifeCycle()) || hasStartedRelease(_surface->lifeCycle());
	}

	bool Window::isClosed() const noexcept
	{
		return _native->lifeCycle() == LifeCycle::Released &&
			   _state->lifeCycle() == LifeCycle::Released &&
			   _surface->lifeCycle() == LifeCycle::Released;
	}

	Widget &Window::root() noexcept
	{
		return _state->root();
	}

	const Widget &Window::root() const noexcept
	{
		return _state->root();
	}

	const spk::Rect2D &Window::geometry() const noexcept
	{
		return _surface->geometry();
	}
	Profiler &Window::profiler() noexcept
	{
		return _state->profiler();
	}
	const Profiler &Window::profiler() const noexcept
	{
		return _state->profiler();
	}
}
