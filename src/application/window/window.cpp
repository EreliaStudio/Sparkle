#include "application/window.hpp"

#include <stdexcept>
#include <utility>
#include <variant>

#include "application/widget.hpp"
#include "gpu/rendering/window_surface.hpp"

namespace spk
{
	Window::Window(std::shared_ptr<Native> native, std::shared_ptr<State> state, std::shared_ptr<WindowSurface> surface) :
		Window(std::move(native), std::move(state), std::move(surface), EventRecordSink{})
	{
	}

	Window::Window(std::shared_ptr<Native> native, std::shared_ptr<State> state, std::shared_ptr<WindowSurface> surface, EventRecordSink eventRecordSink) :
		_native(std::move(native)),
		_state(std::move(state)),
		_surface(std::move(surface)),
		_eventRecordSink(std::move(eventRecordSink))
	{
		_surface->setProfiler(&_state->profiler());
	}

	Window::Window(std::shared_ptr<Native> native, std::shared_ptr<State> state, std::shared_ptr<WindowSurface> surface, spk::ThreadSafeFIFO<EventRecord>::Producer eventRecordProducer) :
		Window(
			std::move(native),
			std::move(state),
			std::move(surface),
			[producer = std::move(eventRecordProducer)](EventRecord record) mutable {
				producer.publish(std::move(record));
			})
	{
	}

	void Window::insertEventRecord(EventRecord record)
	{
		if (isClosed() || isClosing())
		{
			throw std::logic_error("Cannot insert an event record into closing or closed window [" + _state->identifier() + "]");
		}
		if (!_eventRecordSink)
		{
			throw std::logic_error("Window [" + _state->identifier() + "] has no event record producer");
		}

		const Window::Identifier &identifier = _state->identifier();
		std::visit([&identifier](auto &value) {
			value.windowIdentifier = identifier;
		},
				   record);
		_eventRecordSink(std::move(record));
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
