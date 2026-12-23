#include "x11_internal.hpp"

#include <X11/Xatom.h>
#include <X11/Xlib.h>

#include <cerrno>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>

namespace spk::Platform::X11Detail
{
	namespace
	{
		struct Connection
		{
			Display *display = nullptr;
			int screen = 0;
			::Window root = 0;
			Atom wmDelete = 0;
		};

		std::mutex handlerMutex;
		std::unordered_map<::Window, EventHandler> handlers;

		Connection &connection()
		{
			static Connection state = [] {
				XInitThreads();
				Connection result;
				result.display = XOpenDisplay(nullptr);
				if (result.display == nullptr)
				{
					throw std::runtime_error("Unable to open X11 display");
				}
				result.screen = DefaultScreen(result.display);
				result.root = RootWindow(result.display, result.screen);
				result.wmDelete = XInternAtom(result.display, "WM_DELETE_WINDOW", False);
				return result;
			}();
			return state;
		}
	}

	[[noreturn]] void throwLastError(const char *operation)
	{
		throw std::system_error(errno, std::generic_category(), operation);
	}

	Display *display()
	{
		return connection().display;
	}

	int screen() noexcept
	{
		try
		{
			return connection().screen;
		} catch (...)
		{
			return 0;
		}
	}

	::Window rootWindow() noexcept
	{
		try
		{
			return connection().root;
		} catch (...)
		{
			return 0;
		}
	}

	Atom wmDeleteWindow() noexcept
	{
		try
		{
			return connection().wmDelete;
		} catch (...)
		{
			return 0;
		}
	}

	void registerWindow(::Window window, EventHandler handler)
	{
		const std::scoped_lock lock(handlerMutex);
		handlers[window] = std::move(handler);
	}

	void unregisterWindow(::Window window)
	{
		const std::scoped_lock lock(handlerMutex);
		handlers.erase(window);
	}

	void dispatchEvents()
	{
		Display *x11Display = display();
		while (XPending(x11Display) > 0)
		{
			XEvent event{};
			XNextEvent(x11Display, &event);
			EventHandler handler;
			{
				const std::scoped_lock lock(handlerMutex);
				const auto found = handlers.find(event.xany.window);
				if (found == handlers.end())
				{
					continue;
				}
				handler = found->second;
			}
			try
			{
				handler(event);
			} catch (...)
			{
			}
		}
	}
}
