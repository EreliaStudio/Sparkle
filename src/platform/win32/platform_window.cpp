#include "platform/window.hpp"

#include <windowsx.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "platform/win32/window.hpp"

namespace spk::Platform
{
	namespace
	{
		spk::Vector2Int mousePosition(LPARAM lParam) noexcept
		{
			return {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		}

		spk::Mouse::Button mouseButton(UINT message) noexcept
		{
			switch (message)
			{
			case WM_RBUTTONDOWN:
			case WM_RBUTTONUP:
			case WM_RBUTTONDBLCLK:
				return spk::Mouse::Right;
			case WM_MBUTTONDOWN:
			case WM_MBUTTONUP:
			case WM_MBUTTONDBLCLK:
				return spk::Mouse::Middle;
			default:
				return spk::Mouse::Left;
			}
		}

		spk::Keyboard::Key mapKey(WPARAM wParam, LPARAM lParam) noexcept
		{
			UINT key = static_cast<UINT>(wParam);
			if (key == VK_SHIFT)
			{
				key = ::MapVirtualKeyW((lParam >> 16) & 0xFF, MAPVK_VSC_TO_VK_EX);
			}
			else if (key == VK_CONTROL)
			{
				key = (lParam & (1 << 24)) ? VK_RCONTROL : VK_LCONTROL;
			}
			else if (key == VK_MENU)
			{
				key = (lParam & (1 << 24)) ? VK_RMENU : VK_LMENU;
			}
			return key < spk::Keyboard::NbKey ? static_cast<spk::Keyboard::Key>(key) : spk::Keyboard::Unknown;
		}
	}

	struct Window::Class::Impl
	{
		WinAPI::Window::Class windowClass;

		explicit Impl(std::string identifier) : windowClass(std::move(identifier))
		{
		}
	};

	struct Window::Impl
	{
		WinAPI::Window window;
		MessageHandler handler;
		bool mouseTracked = false;
	};

	Window::Class::Class(std::string identifier) : _impl(std::make_unique<Impl>(std::move(identifier)))
	{
	}

	Window::Class::~Class() = default;

	Window::Window() : _impl(std::make_unique<Impl>())
	{
	}

	Window::~Window() = default;

	void Window::create(const Class &windowClass, const CreationInfo &info)
	{
		_impl->handler = info.messageHandler;
		_impl->mouseTracked = false;

		WinAPI::Window::CreationInfo creation;
		creation.title = info.title;
		creation.x = info.x;
		creation.y = info.y;
		creation.width = info.width;
		creation.height = info.height;
		creation.visible = info.visible;
		creation.messageHandler = [this](HWND handle, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT {
			auto publish = [this](WindowEvent event) {
				if (_impl->handler)
				{
					_impl->handler(event);
				}
			};

			switch (message)
			{
			case WM_MOVE:
				publish(WindowEvent{.type = WindowEventType::Moved});
				return 0;
			case WM_SIZE:
				publish(WindowEvent{
					.type = WindowEventType::Resized,
					.size = {
						static_cast<spk::Vector2UInt::value_type>(LOWORD(lParam)),
						static_cast<spk::Vector2UInt::value_type>(HIWORD(lParam))}});
				return 0;
			case WM_SETFOCUS:
				publish(WindowEvent{.type = WindowEventType::FocusGained});
				return 0;
			case WM_KILLFOCUS:
				publish(WindowEvent{.type = WindowEventType::FocusLost});
				return 0;
			case WM_MOUSEMOVE:
				if (!_impl->mouseTracked)
				{
					TRACKMOUSEEVENT track{.cbSize = sizeof(TRACKMOUSEEVENT), .dwFlags = TME_LEAVE, .hwndTrack = handle};
					if (::TrackMouseEvent(&track) == FALSE)
					{
						throw std::system_error(static_cast<int>(::GetLastError()), std::system_category(), "TrackMouseEvent");
					}
					_impl->mouseTracked = true;
					publish(WindowEvent{.type = WindowEventType::MouseEntered});
				}
				publish(WindowEvent{.type = WindowEventType::MouseMoved, .position = mousePosition(lParam)});
				return 0;
			case WM_MOUSELEAVE:
				_impl->mouseTracked = false;
				publish(WindowEvent{.type = WindowEventType::MouseLeft});
				return 0;
			case WM_MOUSEWHEEL:
			case WM_MOUSEHWHEEL:
			{
				const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
				publish(WindowEvent{
					.type = WindowEventType::MouseWheelScrolled,
					.wheel = message == WM_MOUSEHWHEEL ? spk::Vector2(delta, 0.0f) : spk::Vector2(0.0f, delta)});
				return 0;
			}
			case WM_LBUTTONDOWN:
			case WM_RBUTTONDOWN:
			case WM_MBUTTONDOWN:
				::SetCapture(handle);
				publish(WindowEvent{.type = WindowEventType::MouseButtonPressed, .button = mouseButton(message)});
				return 0;
			case WM_LBUTTONUP:
			case WM_RBUTTONUP:
			case WM_MBUTTONUP:
				publish(WindowEvent{.type = WindowEventType::MouseButtonReleased, .button = mouseButton(message)});
				if ((wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) == 0)
				{
					::ReleaseCapture();
				}
				return 0;
			case WM_LBUTTONDBLCLK:
			case WM_RBUTTONDBLCLK:
			case WM_MBUTTONDBLCLK:
				::SetCapture(handle);
				publish(WindowEvent{.type = WindowEventType::MouseButtonDoubleClicked, .button = mouseButton(message)});
				return 0;
			case WM_KEYDOWN:
			case WM_SYSKEYDOWN:
				publish(WindowEvent{.type = WindowEventType::KeyPressed, .key = mapKey(wParam, lParam)});
				return message == WM_SYSKEYDOWN ? ::DefWindowProcW(handle, message, wParam, lParam) : 0;
			case WM_KEYUP:
			case WM_SYSKEYUP:
				publish(WindowEvent{.type = WindowEventType::KeyReleased, .key = mapKey(wParam, lParam)});
				return message == WM_SYSKEYUP ? ::DefWindowProcW(handle, message, wParam, lParam) : 0;
			case WM_CHAR:
				publish(WindowEvent{.type = WindowEventType::TextInput, .glyph = static_cast<wchar_t>(wParam)});
				return 0;
			default:
				return ::DefWindowProcW(handle, message, wParam, lParam);
			}
		};

		_impl->window.create(windowClass._impl->windowClass, creation);
	}

	void Window::destroy()
	{
		_impl->window.destroy();
	}

	void Window::setMousePosition(const spk::Vector2Int &position)
	{
		POINT point{position.x, position.y};
		const HWND windowHandle = _impl->window.handle();
		if (::ClientToScreen(windowHandle, &point) == FALSE)
		{
			throw std::system_error(static_cast<int>(::GetLastError()), std::system_category(), "ClientToScreen");
		}
		if (::SetCursorPos(point.x, point.y) == FALSE)
		{
			throw std::system_error(static_cast<int>(::GetLastError()), std::system_category(), "SetCursorPos");
		}
	}

	bool Window::consumeClosureRequest() noexcept
	{
		return _impl->window.consumeClosureRequest();
	}

	void Window::rethrowPendingException()
	{
		_impl->window.rethrowPendingException();
	}

	std::uintptr_t Window::handle() const noexcept
	{
		return reinterpret_cast<std::uintptr_t>(_impl->window.handle());
	}

	void *Window::nativeDisplay() const noexcept
	{
		return nullptr;
	}

	spk::Rect2D Window::geometry() const
	{
		return _impl->window.geometry();
	}
}
