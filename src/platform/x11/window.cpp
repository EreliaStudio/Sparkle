#include "platform/window.hpp"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "x11_internal.hpp"

namespace spk::Platform
{
	namespace
	{
		constexpr long EventMask =
			StructureNotifyMask | ExposureMask | FocusChangeMask |
			EnterWindowMask | LeaveWindowMask | PointerMotionMask |
			ButtonPressMask | ButtonReleaseMask | KeyPressMask | KeyReleaseMask |
			PropertyChangeMask;

		constexpr unsigned long DoubleClickDelayMilliseconds = 400;
		constexpr int DoubleClickDistance = 4;

		spk::Keyboard::Key mapKeysym(KeySym keysym) noexcept
		{
			if ((keysym >= XK_a && keysym <= XK_z) || (keysym >= XK_A && keysym <= XK_Z))
			{
				const KeySym upper = keysym >= XK_a && keysym <= XK_z ? keysym - XK_a + XK_A : keysym;
				return static_cast<spk::Keyboard::Key>(static_cast<int>(upper));
			}
			if (keysym >= XK_0 && keysym <= XK_9)
			{
				return static_cast<spk::Keyboard::Key>(static_cast<int>(keysym));
			}
			if (keysym >= XK_F1 && keysym <= XK_F24)
			{
				return static_cast<spk::Keyboard::Key>(static_cast<int>(spk::Keyboard::F1) + static_cast<int>(keysym - XK_F1));
			}
			if (keysym >= XK_KP_0 && keysym <= XK_KP_9)
			{
				return static_cast<spk::Keyboard::Key>(static_cast<int>(spk::Keyboard::Numpad0) + static_cast<int>(keysym - XK_KP_0));
			}

			switch (keysym)
			{
			case XK_BackSpace:
				return spk::Keyboard::Backspace;
			case XK_Tab:
			case XK_ISO_Left_Tab:
				return spk::Keyboard::Tab;
			case XK_Clear:
				return spk::Keyboard::Clear;
			case XK_Return:
			case XK_KP_Enter:
				return spk::Keyboard::Return;
			case XK_Shift_L:
				return spk::Keyboard::LeftShift;
			case XK_Shift_R:
				return spk::Keyboard::RightShift;
			case XK_Control_L:
				return spk::Keyboard::LeftControl;
			case XK_Control_R:
				return spk::Keyboard::RightControl;
			case XK_Alt_L:
			case XK_Meta_L:
				return spk::Keyboard::LeftMenu;
			case XK_Alt_R:
			case XK_Meta_R:
				return spk::Keyboard::RightMenu;
			case XK_Shift_Lock:
				return spk::Keyboard::Shift;
			case XK_Pause:
				return spk::Keyboard::Pause;
			case XK_Caps_Lock:
				return spk::Keyboard::Capslock;
			case XK_Escape:
				return spk::Keyboard::Escape;
			case XK_space:
				return spk::Keyboard::Space;
			case XK_Page_Up:
				return spk::Keyboard::Prior;
			case XK_Page_Down:
				return spk::Keyboard::Next;
			case XK_End:
				return spk::Keyboard::End;
			case XK_Home:
				return spk::Keyboard::Home;
			case XK_Left:
				return spk::Keyboard::LeftArrow;
			case XK_Up:
				return spk::Keyboard::UpArrow;
			case XK_Right:
				return spk::Keyboard::RightArrow;
			case XK_Down:
				return spk::Keyboard::DownArrow;
			case XK_Select:
				return spk::Keyboard::Select;
			case XK_Print:
			case XK_Sys_Req:
				return spk::Keyboard::Print;
			case XK_Execute:
				return spk::Keyboard::Execute;
			case XK_Insert:
				return spk::Keyboard::Insert;
			case XK_Delete:
				return spk::Keyboard::Delete;
			case XK_Help:
				return spk::Keyboard::Help;
			case XK_Super_L:
				return spk::Keyboard::LeftWindows;
			case XK_Super_R:
				return spk::Keyboard::RightWindows;
			case XK_Menu:
				return spk::Keyboard::App;
#ifdef XK_Sleep
			case XK_Sleep:
				return spk::Keyboard::Sleep;
#endif
			case XK_Num_Lock:
				return spk::Keyboard::NumLock;
			case XK_Scroll_Lock:
				return spk::Keyboard::Scroll;
			case XK_semicolon:
				return spk::Keyboard::SemiColon;
			case XK_plus:
			case XK_equal:
				return spk::Keyboard::Plus;
			case XK_comma:
				return spk::Keyboard::Comma;
			case XK_minus:
				return spk::Keyboard::Minus;
			case XK_period:
				return spk::Keyboard::Period;
			case XK_question:
			case XK_slash:
				return spk::Keyboard::QuestionMark;
			case XK_asciitilde:
			case XK_grave:
				return spk::Keyboard::Tilde;
			case XK_bracketleft:
				return spk::Keyboard::LeftBracket;
			case XK_backslash:
			case XK_bar:
				return spk::Keyboard::VerticalLine;
			case XK_bracketright:
				return spk::Keyboard::RightBracket;
			case XK_apostrophe:
			case XK_quotedbl:
				return spk::Keyboard::Quote;
			case XK_less:
			case XK_greater:
			case XK_guillemotleft:
			case XK_guillemotright:
				return spk::Keyboard::AngleBracket;
			case XK_KP_Multiply:
				return spk::Keyboard::NumpadMultiply;
			case XK_KP_Add:
				return spk::Keyboard::NumpadPlus;
			case XK_KP_Separator:
				return spk::Keyboard::NumpadSeparator;
			case XK_KP_Subtract:
				return spk::Keyboard::NumpadMinus;
			case XK_KP_Decimal:
				return spk::Keyboard::NumpadDecimal;
			case XK_KP_Divide:
				return spk::Keyboard::NumpadDivide;
			default:
				return spk::Keyboard::Unknown;
			}
		}

		spk::Mouse::Button mouseButton(unsigned int button) noexcept
		{
			switch (button)
			{
			case Button2:
				return spk::Mouse::Middle;
			case Button3:
				return spk::Mouse::Right;
			default:
				return spk::Mouse::Left;
			}
		}

		std::u32string decodeText(const char *bytes, int length)
		{
			std::u32string result;
			int index = 0;
			while (index < length)
			{
				const auto first = static_cast<unsigned char>(bytes[index]);
				char32_t codepoint = first;
				int remaining = 0;
				if ((first & 0x80u) == 0)
				{
					remaining = 0;
				}
				else if ((first & 0xE0u) == 0xC0u)
				{
					codepoint = first & 0x1Fu;
					remaining = 1;
				}
				else if ((first & 0xF0u) == 0xE0u)
				{
					codepoint = first & 0x0Fu;
					remaining = 2;
				}
				else if ((first & 0xF8u) == 0xF0u)
				{
					codepoint = first & 0x07u;
					remaining = 3;
				}
				else
				{
					result.push_back(static_cast<char32_t>(0xFFFD));
					++index;
					continue;
				}
				if (index + remaining >= length)
				{
					result.push_back(static_cast<char32_t>(0xFFFD));
					++index;
					continue;
				}
				bool valid = true;
				for (int offset = 1; offset <= remaining; ++offset)
				{
					const auto next = static_cast<unsigned char>(bytes[index + offset]);
					if ((next & 0xC0u) != 0x80u)
					{
						valid = false;
						break;
					}
					codepoint = (codepoint << 6) | (next & 0x3Fu);
				}
				if (!valid)
				{
					result.push_back(static_cast<char32_t>(0xFFFD));
					++index;
					continue;
				}
				result.push_back(codepoint);
				index += remaining + 1;
			}
			return result;
		}
	}

	struct Window::Class::Impl
	{
		std::string identifier;

		explicit Impl(std::string identifier) :
			identifier(std::move(identifier))
		{
		}
	};

	struct Window::Impl
	{
		std::string classIdentifier;
		::Window window = 0;
		MessageHandler handler;
		std::exception_ptr pendingException;
		bool destroying = false;
		bool closureRequested = false;
		bool closureDispatched = false;
		bool focused = false;
		bool mouseInside = false;
		unsigned int lastButton = 0;
		Time lastButtonTime = 0;
		int lastButtonX = 0;
		int lastButtonY = 0;
		int lastWidth = 0;
		int lastHeight = 0;
		int lastX = 0;
		int lastY = 0;

		void publish(WindowEvent event)
		{
			if (!handler)
			{
				return;
			}
			try
			{
				handler(event);
			} catch (...)
			{
				if (pendingException == nullptr)
				{
					pendingException = std::current_exception();
				}
			}
		}

		void applyTitle(Display *display, const std::string &title)
		{
			XStoreName(display, window, title.c_str());
			const Atom netWmName = XInternAtom(display, "_NET_WM_NAME", False);
			const Atom utf8 = XInternAtom(display, "UTF8_STRING", False);
			if (netWmName != None && utf8 != None)
			{
				XChangeProperty(
					display,
					window,
					netWmName,
					utf8,
					8,
					PropModeReplace,
					reinterpret_cast<const unsigned char *>(title.data()),
					static_cast<int>(title.size()));
			}
		}

		void handleButtonPress(const XButtonEvent &event)
		{
			const unsigned int button = event.button;
			if (button >= 4 && button <= 7)
			{
				spk::Vector2 wheel{0.0f, 0.0f};
				switch (button)
				{
				case 4:
					wheel = {0.0f, 1.0f};
					break;
				case 5:
					wheel = {0.0f, -1.0f};
					break;
				case 6:
					wheel = {-1.0f, 0.0f};
					break;
				case 7:
					wheel = {1.0f, 0.0f};
					break;
				}
				publish(WindowEvent{.type = WindowEventType::MouseWheelScrolled, .wheel = wheel});
				return;
			}
			if (button < 1 || button > 3)
			{
				return;
			}

			const spk::Mouse::Button mapped = mouseButton(button);
			const bool doubleClicked =
				lastButton == button &&
				event.time >= lastButtonTime &&
				event.time - lastButtonTime <= DoubleClickDelayMilliseconds &&
				std::abs(event.x - lastButtonX) <= DoubleClickDistance &&
				std::abs(event.y - lastButtonY) <= DoubleClickDistance;

			publish(WindowEvent{.type = doubleClicked ? WindowEventType::MouseButtonDoubleClicked : WindowEventType::MouseButtonPressed, .position = {event.x, event.y}, .button = mapped});

			if (doubleClicked)
			{
				lastButtonTime = 0;
			}
			else
			{
				lastButton = button;
				lastButtonTime = event.time;
				lastButtonX = event.x;
				lastButtonY = event.y;
			}
		}

		void handleKey(const XKeyEvent &event, bool pressed)
		{
			XKeyEvent keyEvent = event;
			KeySym keysym = XLookupKeysym(&keyEvent, 0);
			if (keysym == NoSymbol)
			{
				keysym = XLookupKeysym(&keyEvent, 1);
			}
			const spk::Keyboard::Key key = mapKeysym(keysym);
			if (!pressed)
			{
				publish(WindowEvent{.type = WindowEventType::KeyReleased, .key = key});
				return;
			}

			publish(WindowEvent{.type = WindowEventType::KeyPressed, .key = key});
			char buffer[16]{};
			KeySym ignored = NoSymbol;
			const int length = XLookupString(&keyEvent, buffer, static_cast<int>(sizeof(buffer)), &ignored, nullptr);
			if (length > 0)
			{
				for (const char32_t glyph : decodeText(buffer, length))
				{
					if (glyph >= U' ')
					{
						publish(WindowEvent{.type = WindowEventType::TextInput, .glyph = glyph});
					}
				}
			}
		}

		void process(const XEvent &event)
		{
			if (destroying || window == 0 || event.xany.window != window)
			{
				return;
			}

			switch (event.type)
			{
			case ConfigureNotify:
				if (event.xconfigure.width != lastWidth || event.xconfigure.height != lastHeight)
				{
					lastWidth = event.xconfigure.width;
					lastHeight = event.xconfigure.height;
					publish(WindowEvent{.type = WindowEventType::Resized, .size = {static_cast<spk::Vector2UInt::value_type>(lastWidth), static_cast<spk::Vector2UInt::value_type>(lastHeight)}});
				}
				if (event.xconfigure.x != lastX || event.xconfigure.y != lastY)
				{
					lastX = event.xconfigure.x;
					lastY = event.xconfigure.y;
					publish(WindowEvent{.type = WindowEventType::Moved});
				}
				break;
			case FocusIn:
				if (!focused)
				{
					focused = true;
					publish(WindowEvent{.type = WindowEventType::FocusGained});
				}
				break;
			case FocusOut:
				if (focused)
				{
					focused = false;
					publish(WindowEvent{.type = WindowEventType::FocusLost});
				}
				break;
			case EnterNotify:
				if (!mouseInside)
				{
					mouseInside = true;
					publish(WindowEvent{.type = WindowEventType::MouseEntered, .position = {event.xcrossing.x, event.xcrossing.y}});
				}
				break;
			case LeaveNotify:
				if (mouseInside)
				{
					mouseInside = false;
					publish(WindowEvent{.type = WindowEventType::MouseLeft});
				}
				break;
			case MotionNotify:
				publish(WindowEvent{.type = WindowEventType::MouseMoved, .position = {event.xmotion.x, event.xmotion.y}});
				break;
			case ButtonPress:
				handleButtonPress(event.xbutton);
				break;
			case ButtonRelease:
			{
				const unsigned int button = event.xbutton.button;
				if (button >= 1 && button <= 3)
				{
					publish(WindowEvent{.type = WindowEventType::MouseButtonReleased, .position = {event.xbutton.x, event.xbutton.y}, .button = mouseButton(button)});
				}
				break;
			}
			case KeyPress:
				handleKey(event.xkey, true);
				break;
			case KeyRelease:
				handleKey(event.xkey, false);
				break;
			case ClientMessage:
				if (event.xclient.format == 32 &&
					static_cast<Atom>(event.xclient.data.l[0]) == X11Detail::wmDeleteWindow())
				{
					closureRequested = true;
				}
				break;
			default:
				break;
			}
		}
	};

	Window::Class::Class(std::string identifier) :
		_impl(std::make_unique<Impl>(std::move(identifier)))
	{
	}

	Window::Class::~Class() = default;

	Window::Window() :
		_impl(std::make_unique<Impl>())
	{
	}

	Window::~Window()
	{
		if (_impl->window == 0)
		{
			return;
		}
		try
		{
			destroy();
		} catch (...)
		{
		}
	}

	void Window::create(const Class &windowClass, const CreationInfo &info)
	{
		if (_impl->window != 0)
		{
			throw std::logic_error("The X11 window is already created");
		}

		Display *x11Display = X11Detail::display();
		_impl->classIdentifier = windowClass._impl->identifier;
		_impl->handler = info.messageHandler;
		_impl->pendingException = nullptr;
		_impl->destroying = false;
		_impl->closureRequested = false;
		_impl->closureDispatched = false;
		_impl->focused = false;
		_impl->mouseInside = false;
		_impl->lastButton = 0;
		_impl->lastButtonTime = 0;
		_impl->lastWidth = static_cast<int>(info.width);
		_impl->lastHeight = static_cast<int>(info.height);
		_impl->lastX = info.x;
		_impl->lastY = info.y;

		const unsigned int width = std::max<std::uint32_t>(1u, info.width);
		const unsigned int height = std::max<std::uint32_t>(1u, info.height);
		const ::Window handle = XCreateSimpleWindow(
			x11Display,
			X11Detail::rootWindow(),
			info.x,
			info.y,
			width,
			height,
			0,
			0,
			0);
		if (handle == 0)
		{
			X11Detail::throwLastError("XCreateSimpleWindow");
		}
		_impl->window = handle;

		try
		{
			XSelectInput(x11Display, handle, EventMask);
			_impl->applyTitle(x11Display, info.title);
			XClassHint hint{
				.res_name = const_cast<char *>(_impl->classIdentifier.c_str()),
				.res_class = const_cast<char *>(_impl->classIdentifier.c_str())};
			XSetClassHint(x11Display, handle, &hint);
			const Atom wmDelete = X11Detail::wmDeleteWindow();
			if (wmDelete != None)
			{
				XSetWMProtocols(x11Display, handle, const_cast<Atom *>(&wmDelete), 1);
			}
			X11Detail::registerWindow(handle, [this](const XEvent &event) {
				_impl->process(event);
			});
			if (info.visible)
			{
				XMapWindow(x11Display, handle);
			}
			XFlush(x11Display);
		} catch (...)
		{
			X11Detail::unregisterWindow(handle);
			XDestroyWindow(x11Display, handle);
			_impl->window = 0;
			throw;
		}
	}

	void Window::destroy()
	{
		if (_impl->window == 0 || _impl->destroying)
		{
			return;
		}
		_impl->destroying = true;
		const ::Window handle = _impl->window;
		X11Detail::unregisterWindow(handle);
		Display *x11Display = X11Detail::display();
		XDestroyWindow(x11Display, handle);
		XFlush(x11Display);
		_impl->window = 0;
		_impl->destroying = false;
		_impl->focused = false;
		_impl->mouseInside = false;
	}

	void Window::setMousePosition(const spk::Vector2Int &position)
	{
		if (_impl->window == 0)
		{
			throw std::logic_error("Cannot set the mouse position on an uninitialized X11 window");
		}
		Display *x11Display = X11Detail::display();
		if (XWarpPointer(x11Display, None, _impl->window, 0, 0, 0, 0, position.x, position.y) == 0)
		{
			X11Detail::throwLastError("XWarpPointer");
		}
		XFlush(x11Display);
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

	void Window::rethrowPendingException()
	{
		if (_impl->pendingException == nullptr)
		{
			return;
		}
		std::exception_ptr exception = std::exchange(_impl->pendingException, nullptr);
		std::rethrow_exception(exception);
	}

	std::uintptr_t Window::handle() const noexcept
	{
		return static_cast<std::uintptr_t>(_impl->window);
	}

	void *Window::nativeDisplay() const noexcept
	{
		try
		{
			return static_cast<void *>(X11Detail::display());
		} catch (...)
		{
			return nullptr;
		}
	}

	spk::Rect2D Window::geometry() const
	{
		if (_impl->window == 0)
		{
			throw std::logic_error("Cannot retrieve the geometry of an uninitialized X11 window");
		}
		Display *x11Display = X11Detail::display();
		::Window root = 0;
		int x = 0;
		int y = 0;
		unsigned int width = 0;
		unsigned int height = 0;
		unsigned int border = 0;
		unsigned int depth = 0;
		if (XGetGeometry(x11Display, _impl->window, &root, &x, &y, &width, &height, &border, &depth) == 0)
		{
			X11Detail::throwLastError("XGetGeometry");
		}
		return spk::Rect2D{
			.anchor = {0, 0},
			.size = {width, height}};
	}
}
