#pragma once

#include <X11/Xlib.h>

#include <functional>

namespace spk::Platform::X11Detail
{
	[[noreturn]] void throwLastError(const char *operation);

	Display *display();
	int screen() noexcept;
	::Window rootWindow() noexcept;
	Atom wmDeleteWindow() noexcept;

	using EventHandler = std::function<void(const XEvent &)>;
	void registerWindow(::Window window, EventHandler handler);
	void unregisterWindow(::Window window);
	void dispatchEvents();
}
