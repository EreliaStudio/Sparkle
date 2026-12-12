#include "core/window.hpp"

#include <utility>

#include "exception.hpp"
#include "ui/widget.hpp"

namespace spk
{
	Window::Window(std::shared_ptr<Native> native, std::shared_ptr<State> state, std::shared_ptr<Surface> surface) :
		_native(std::move(native)),
		_state(std::move(state)),
		_surface(std::move(surface))
	{
		_surface->setProfiler(&_state->profiler());
	}

	Window::Window(
		Identifier identifier,
		std::shared_ptr<Native> native,
		std::shared_ptr<State> state,
		std::shared_ptr<Surface> surface,
		ThreadSafeFIFO<EventRecord>::Producer eventRecordProducer) :
		Window(std::move(native), std::move(state), std::move(surface))
	{
		_identifier = std::move(identifier);
		_eventRecordProducer.emplace(std::move(eventRecordProducer));
	}

	void Window::insertEventRecord(EventRecord record)
	{
		if (!_eventRecordProducer.has_value())
		{
			throw spk::Exception("Cannot insert an event into a window without an event producer");
		}
		if (isClosing() || isClosed())
		{
			throw spk::Exception("Cannot insert an event into closing or closed window [" + _identifier + "]");
		}

		std::visit([this](auto &value) {
			value.windowIdentifier = _identifier;
		},
				   record);
		_eventRecordProducer->publish(std::move(record));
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
