#include "kernel/window.hpp"

#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "kernel/window/x11/window_internal.hpp"

namespace spk::Kernel
{
	namespace
	{
		std::once_flag x11ThreadsOnce;
		std::mutex displayMutex;
		std::atomic<Display *> sharedDisplay{nullptr};

		void ensureX11Threads()
		{
			std::call_once(x11ThreadsOnce, [] {
				XInitThreads();
			});
		}

		Display *requireDisplay()
		{
			if (Display *display = sharedDisplay.load(std::memory_order_acquire))
			{
				return display;
			}
			ensureX11Threads();
			const std::scoped_lock lock(displayMutex);
			Display *display = sharedDisplay.load(std::memory_order_relaxed);
			if (display == nullptr)
			{
				display = XOpenDisplay(nullptr);
				if (display == nullptr)
				{
					throw std::runtime_error("Unable to open an X11 display");
				}
				sharedDisplay.store(display, std::memory_order_release);
			}
			return display;
		}

		Event::MouseButton mouseButton(unsigned int button) noexcept
		{
			switch (button)
			{
			case Button2:
				return Event::MouseButton::Middle;
			case Button3:
				return Event::MouseButton::Right;
			default:
				return Event::MouseButton::Left;
			}
		}

		std::uint32_t keyFromKeysym(KeySym keysym, unsigned int state) noexcept
		{
			if (keysym >= XK_a && keysym <= XK_z)
			{
				return static_cast<std::uint32_t>('A' + (keysym - XK_a));
			}
			if (keysym >= XK_A && keysym <= XK_Z)
			{
				return static_cast<std::uint32_t>('A' + (keysym - XK_A));
			}
			if (keysym >= XK_0 && keysym <= XK_9)
			{
				return static_cast<std::uint32_t>('0' + (keysym - XK_0));
			}
			if (keysym >= XK_F1 && keysym <= XK_F24)
			{
				return static_cast<std::uint32_t>(112 + (keysym - XK_F1));
			}
			if (keysym >= XK_KP_0 && keysym <= XK_KP_9)
			{
				return static_cast<std::uint32_t>(96 + (keysym - XK_KP_0));
			}

			switch (keysym)
			{
			case XK_BackSpace:
				return 8;
			case XK_Tab:
				return 9;
			case XK_Clear:
				return 12;
			case XK_Return:
			case XK_KP_Enter:
				return 13;
			case XK_Pause:
				return 19;
			case XK_Caps_Lock:
				return 20;
			case XK_Escape:
				return 27;
			case XK_space:
				return 32;
			case XK_Prior:
				return 33;
			case XK_Next:
				return 34;
			case XK_End:
				return 35;
			case XK_Home:
				return 36;
			case XK_Left:
				return 37;
			case XK_Up:
				return 38;
			case XK_Right:
				return 39;
			case XK_Down:
				return 40;
			case XK_Insert:
				return 45;
			case XK_Delete:
				return 46;
			case XK_Shift_L:
				return 160;
			case XK_Shift_R:
				return 161;
			case XK_Control_L:
				return 162;
			case XK_Control_R:
				return 163;
			case XK_Alt_L:
			case XK_Meta_L:
				return 164;
			case XK_Alt_R:
			case XK_Meta_R:
				return 165;
			case XK_Num_Lock:
				return 144;
			case XK_Scroll_Lock:
				return 145;
			case XK_KP_Multiply:
				return 106;
			case XK_KP_Add:
				return 107;
			case XK_KP_Separator:
				return 108;
			case XK_KP_Subtract:
				return 109;
			case XK_KP_Decimal:
				return 110;
			case XK_KP_Divide:
				return 111;
			case XK_semicolon:
			case XK_colon:
				return 186;
			case XK_plus:
			case XK_equal:
				return 187;
			case XK_comma:
			case XK_less:
				return 188;
			case XK_minus:
			case XK_underscore:
				return 189;
			case XK_period:
			case XK_greater:
				return 190;
			case XK_slash:
			case XK_question:
				return 191;
			case XK_grave:
			case XK_asciitilde:
				return 192;
			case XK_bracketleft:
			case XK_braceleft:
				return 219;
			case XK_backslash:
			case XK_bar:
				return 220;
			case XK_bracketright:
			case XK_braceright:
				return 221;
			case XK_apostrophe:
			case XK_quotedbl:
				return 222;
			default:
				(void)state;
				return 223;
			}
		}

		std::optional<char32_t> glyphFromEvent(const XKeyEvent &event) noexcept
		{
			if ((event.state & (ControlMask | Mod1Mask)) != 0)
			{
				return std::nullopt;
			}
			char buffer[16]{};
			KeySym keysym = NoSymbol;
			const int length = ::XLookupString(const_cast<XKeyEvent *>(&event), buffer, sizeof(buffer), &keysym, nullptr);
			if (length <= 0)
			{
				return std::nullopt;
			}
			const auto byte = static_cast<unsigned char>(buffer[0]);
			if (byte < 0x20u || byte == 0x7Fu)
			{
				return std::nullopt;
			}
			if (byte < 0x80u)
			{
				return static_cast<char32_t>(byte);
			}
			char32_t value = 0;
			int continuation = 0;
			if ((byte & 0xE0u) == 0xC0u)
			{
				value = byte & 0x1Fu;
				continuation = 1;
			}
			else if ((byte & 0xF0u) == 0xE0u)
			{
				value = byte & 0x0Fu;
				continuation = 2;
			}
			else if ((byte & 0xF8u) == 0xF0u)
			{
				value = byte & 0x07u;
				continuation = 3;
			}
			else
			{
				return static_cast<char32_t>(0xFFFD);
			}
			if (length <= continuation)
			{
				return static_cast<char32_t>(0xFFFD);
			}
			for (int index = 1; index <= continuation; ++index)
			{
				const auto next = static_cast<unsigned char>(buffer[index]);
				if ((next & 0xC0u) != 0x80u)
				{
					return static_cast<char32_t>(0xFFFD);
				}
				value = (value << 6) | (next & 0x3Fu);
			}
			return value;
		}
	}

	struct WindowImpl;
	std::mutex registryMutex;
	std::unordered_map<::Window, WindowImpl *> windowRegistry;

	struct WindowImpl
	{
		Display *display = nullptr;
		::Window handle = 0;
		bool destroying = false;
		bool closureRequested = false;
		bool closureDispatched = false;
		bool mouseInside = false;
		int lastX = 0;
		int lastY = 0;
		std::uint32_t lastWidth = 0;
		std::uint32_t lastHeight = 0;
		unsigned int lastButton = 0;
		std::chrono::steady_clock::time_point lastPress{};
		int lastPressX = 0;
		int lastPressY = 0;
		Window::MessageHandler messageHandler;
		std::exception_ptr pendingException;

		void dispatch(Event::Event event) noexcept
		{
			try
			{
				if (messageHandler)
				{
					(void)messageHandler(event);
				}
			} catch (...)
			{
				if (pendingException == nullptr)
				{
					pendingException = std::current_exception();
				}
			}
		}

		void process(const XEvent &xevent) noexcept
		{
			if (xevent.type == ClientMessage)
			{
				const Atom wmProtocols = ::XInternAtom(display, "WM_PROTOCOLS", False);
				const Atom wmDeleteWindow = ::XInternAtom(display, "WM_DELETE_WINDOW", False);
				if (xevent.xclient.message_type == wmProtocols &&
					xevent.xclient.format == 32 &&
					static_cast<Atom>(xevent.xclient.data.l[0]) == wmDeleteWindow)
				{
					closureRequested = true;
				}
				return;
			}
			if (xevent.type == DestroyNotify)
			{
				return;
			}
			if (xevent.type == ConfigureNotify)
			{
				const auto width = static_cast<std::uint32_t>(std::max(0, xevent.xconfigure.width));
				const auto height = static_cast<std::uint32_t>(std::max(0, xevent.xconfigure.height));
				const bool moved = xevent.xconfigure.x != lastX || xevent.xconfigure.y != lastY;
				const bool resized = width != lastWidth || height != lastHeight;
				lastX = xevent.xconfigure.x;
				lastY = xevent.xconfigure.y;
				lastWidth = width;
				lastHeight = height;
				if (moved)
				{
					dispatch(Event::WindowMoved{});
				}
				if (resized)
				{
					dispatch(Event::WindowResized{.width = width, .height = height});
				}
				return;
			}
			switch (xevent.type)
			{
			case FocusIn:
				dispatch(Event::WindowFocusGained{});
				break;
			case FocusOut:
				dispatch(Event::WindowFocusLost{});
				break;
			case EnterNotify:
				mouseInside = true;
				dispatch(Event::MouseEntered{});
				break;
			case LeaveNotify:
				if (mouseInside)
				{
					mouseInside = false;
					dispatch(Event::MouseLeft{});
				}
				break;
			case MotionNotify:
				if (!mouseInside)
				{
					mouseInside = true;
					dispatch(Event::MouseEntered{});
				}
				dispatch(Event::MouseMoved{.position = {xevent.xmotion.x, xevent.xmotion.y}});
				break;
			case ButtonPress:
			{
				const unsigned int button = xevent.xbutton.button;
				if (button >= Button4 && button <= 7u)
				{
					spk::Vector2 value{};
					if (button == Button4)
					{
						value = {0.0f, 1.0f};
					}
					else if (button == Button5)
					{
						value = {0.0f, -1.0f};
					}
					else if (button == 6u)
					{
						value = {-1.0f, 0.0f};
					}
					else
					{
						value = {1.0f, 0.0f};
					}
					dispatch(Event::MouseWheelScrolled{.value = value});
					break;
				}
				const auto now = std::chrono::steady_clock::now();
				const bool doubleClick =
					lastButton == button &&
					(now - lastPress) < std::chrono::milliseconds(400) &&
					std::abs(xevent.xbutton.x - lastPressX) <= 4 &&
					std::abs(xevent.xbutton.y - lastPressY) <= 4;
				if (doubleClick)
				{
					lastButton = 0;
					dispatch(Event::MouseButtonDoubleClicked{.button = mouseButton(button)});
				}
				else
				{
					lastButton = button;
					lastPress = now;
					lastPressX = xevent.xbutton.x;
					lastPressY = xevent.xbutton.y;
					dispatch(Event::MouseButtonPressed{.button = mouseButton(button)});
				}
				break;
			}
			case ButtonRelease:
				if (xevent.xbutton.button <= Button3)
				{
					dispatch(Event::MouseButtonReleased{.button = mouseButton(xevent.xbutton.button)});
				}
				break;
			case KeyPress:
			{
				const KeySym keysym = ::XLookupKeysym(const_cast<XKeyEvent *>(&xevent.xkey), 0);
				dispatch(Event::KeyPressed{.key = keyFromKeysym(keysym, xevent.xkey.state)});
				if (const auto glyph = glyphFromEvent(xevent.xkey))
				{
					dispatch(Event::TextInput{.glyph = *glyph});
				}
				break;
			}
			case KeyRelease:
			{
				const KeySym keysym = ::XLookupKeysym(const_cast<XKeyEvent *>(&xevent.xkey), 0);
				dispatch(Event::KeyReleased{.key = keyFromKeysym(keysym, xevent.xkey.state)});
				break;
			}
			default:
				break;
			}
		}

		void unregister() noexcept
		{
			if (handle != 0)
			{
				const std::scoped_lock lock(registryMutex);
				const auto it = windowRegistry.find(handle);
				if (it != windowRegistry.end() && it->second == this)
				{
					windowRegistry.erase(it);
				}
				handle = 0;
			}
		}

		~WindowImpl()
		{
			if (handle != 0 && display != nullptr)
			{
				const ::Window nativeHandle = handle;
				unregister();
				::XDestroyWindow(display, nativeHandle);
				::XFlush(display);
			}
		}
	};

	struct Window::Impl : WindowImpl
	{
	};

	struct Window::Class::Impl
	{
		std::string identifier;

		explicit Impl(std::string classIdentifier) :
			identifier(std::move(classIdentifier))
		{
			if (identifier.empty())
			{
				throw std::invalid_argument("Window class identifier must not be empty");
			}
		}
	};

	namespace Platform
	{
		Display *ensureDisplay()
		{
			return requireDisplay();
		}

		Display *currentDisplay() noexcept
		{
			return sharedDisplay.load(std::memory_order_acquire);
		}

		bool hasPendingEvents() noexcept
		{
			Display *display = sharedDisplay.load(std::memory_order_acquire);
			return display != nullptr && ::XPending(display) > 0;
		}

		void dispatchPendingEvents() noexcept
		{
			Display *display = sharedDisplay.load(std::memory_order_acquire);
			if (display == nullptr)
			{
				return;
			}
			while (::XPending(display) > 0)
			{
				XEvent event{};
				::XNextEvent(display, &event);
				WindowImpl *window = nullptr;
				{
					const std::scoped_lock lock(registryMutex);
					const auto it = windowRegistry.find(event.xany.window);
					if (it != windowRegistry.end())
					{
						window = it->second;
					}
				}
				if (window != nullptr)
				{
					window->process(event);
				}
			}
		}

		int connectionFd() noexcept
		{
			Display *display = sharedDisplay.load(std::memory_order_acquire);
			return display != nullptr ? ConnectionNumber(display) : -1;
		}
	}

	Window::Class::Class(std::string identifier) :
		_impl(std::make_unique<Impl>(std::move(identifier)))
	{
	}

	Window::Class::~Class() = default;

	Window::Window() :
		_impl(std::make_unique<Impl>())
	{
	}

	Window::~Window() = default;

	void Window::create(const Class &windowClass, const CreationInfo &info)
	{
		if (_impl->handle != 0)
		{
			throw std::logic_error("The kernel window is already created");
		}
		Display *display = requireDisplay();
		_impl->display = display;
		_impl->closureRequested = false;
		_impl->closureDispatched = false;
		_impl->destroying = false;
		_impl->mouseInside = false;
		_impl->messageHandler = info.messageHandler;
		_impl->lastX = info.x;
		_impl->lastY = info.y;
		_impl->lastWidth = info.width;
		_impl->lastHeight = info.height;

		const int screen = DefaultScreen(display);
		const ::Window handle = ::XCreateSimpleWindow(
			display,
			RootWindow(display, screen),
			info.x,
			info.y,
			std::max(1u, info.width),
			std::max(1u, info.height),
			0,
			BlackPixel(display, screen),
			WhitePixel(display, screen));
		if (handle == 0)
		{
			throw std::runtime_error("Unable to create an X11 window");
		}
		_impl->handle = handle;
		{
			const std::scoped_lock lock(registryMutex);
			windowRegistry.emplace(handle, _impl.get());
		}

		::XSelectInput(
			display,
			handle,
			StructureNotifyMask |
				FocusChangeMask |
				KeyPressMask |
				KeyReleaseMask |
				ButtonPressMask |
				ButtonReleaseMask |
				PointerMotionMask |
				EnterWindowMask |
				LeaveWindowMask);
		::XStoreName(display, handle, info.title.c_str());
		const Atom netWmName = ::XInternAtom(display, "_NET_WM_NAME", False);
		const Atom utf8String = ::XInternAtom(display, "UTF8_STRING", False);
		if (netWmName != None && utf8String != None)
		{
			::XChangeProperty(
				display,
				handle,
				netWmName,
				utf8String,
				8,
				PropModeReplace,
				reinterpret_cast<const unsigned char *>(info.title.data()),
				static_cast<int>(info.title.size()));
		}

		XClassHint classHint{};
		classHint.res_name = const_cast<char *>(windowClass._impl->identifier.c_str());
		classHint.res_class = const_cast<char *>("Sparkle");
		::XSetClassHint(display, handle, &classHint);

		Atom wmDeleteWindow = ::XInternAtom(display, "WM_DELETE_WINDOW", False);
		::XSetWMProtocols(display, handle, &wmDeleteWindow, 1);

		if (info.visible)
		{
			::XMapWindow(display, handle);
		}
		::XFlush(display);
	}

	void Window::destroy()
	{
		if (_impl->handle == 0 || _impl->destroying)
		{
			return;
		}
		_impl->destroying = true;
		const ::Window handle = _impl->handle;
		_impl->unregister();
		::XDestroyWindow(_impl->display, handle);
		::XFlush(_impl->display);
		_impl->destroying = false;
	}

	bool Window::consumeClosureRequest() noexcept
	{
		if (!_impl->closureRequested || _impl->closureDispatched)
		{
			return false;
		}
		_impl->closureDispatched = true;
		return true;
	}

	std::uintptr_t Window::nativeHandle() const noexcept
	{
		return static_cast<std::uintptr_t>(_impl->handle);
	}

	void Window::rethrowPendingException()
	{
		if (_impl->pendingException == nullptr)
		{
			return;
		}
		std::exception_ptr exception = std::exchange(_impl->pendingException, nullptr);
		std::rethrow_exception(exception);
	}

	void Window::setCursorPosition(const spk::Vector2Int &position) const
	{
		if (_impl->handle == 0)
		{
			throw std::logic_error("Cannot position the cursor for an uninitialized window");
		}
		int rootX = 0;
		int rootY = 0;
		::Window child = 0;
		::XTranslateCoordinates(
			_impl->display,
			_impl->handle,
			RootWindow(_impl->display, DefaultScreen(_impl->display)),
			position.x,
			position.y,
			&rootX,
			&rootY,
			&child);
		::XWarpPointer(
			_impl->display,
			None,
			RootWindow(_impl->display, DefaultScreen(_impl->display)),
			0,
			0,
			0,
			0,
			rootX,
			rootY);
		::XFlush(_impl->display);
	}

	spk::Rect2D Window::geometry() const
	{
		if (_impl->handle == 0)
		{
			throw std::logic_error("Cannot retrieve the geometry of an uninitialized window");
		}
		XWindowAttributes attributes{};
		if (::XGetWindowAttributes(_impl->display, _impl->handle, &attributes) == 0)
		{
			throw std::runtime_error("Unable to query X11 window geometry");
		}
		return spk::Rect2D{
			.anchor = {0, 0},
			.size = {
				static_cast<std::uint32_t>(std::max(0, attributes.width)),
				static_cast<std::uint32_t>(std::max(0, attributes.height))}};
	}
}
