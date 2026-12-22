#include "kernel/window/window.hpp"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdint>
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace spk::Kernel
{
	namespace
	{
		[[noreturn]] void throwLastError(std::string_view operation)
		{
			throw std::system_error(
				static_cast<int>(::GetLastError()),
				std::system_category(),
				std::string(operation));
		}

		int wideSize(std::string_view value)
		{
			const int result = ::MultiByteToWideChar(
				CP_UTF8,
				MB_ERR_INVALID_CHARS,
				value.data(),
				static_cast<int>(value.size()),
				nullptr,
				0);
			if (result == 0)
			{
				throwLastError("MultiByteToWideChar");
			}
			return result;
		}

		std::wstring toWide(std::string_view value)
		{
			if (value.empty())
			{
				return {};
			}
			std::wstring result(static_cast<std::size_t>(wideSize(value)), L'\0');
			const int converted = ::MultiByteToWideChar(
				CP_UTF8,
				MB_ERR_INVALID_CHARS,
				value.data(),
				static_cast<int>(value.size()),
				result.data(),
				static_cast<int>(result.size()));
			if (converted == 0)
			{
				throwLastError("MultiByteToWideChar");
			}
			return result;
		}

		Event::MouseButton mouseButtonFromMessage(UINT message) noexcept
		{
			switch (message)
			{
			case WM_RBUTTONDOWN:
			case WM_RBUTTONUP:
			case WM_RBUTTONDBLCLK:
				return Event::MouseButton::Right;
			case WM_MBUTTONDOWN:
			case WM_MBUTTONUP:
			case WM_MBUTTONDBLCLK:
				return Event::MouseButton::Middle;
			default:
				return Event::MouseButton::Left;
			}
		}

		std::uint32_t keyFromMessage(WPARAM wParam, LPARAM lParam) noexcept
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
			return key < 255u ? static_cast<std::uint32_t>(key) : 223u;
		}

		spk::Vector2Int mousePosition(LPARAM lParam) noexcept
		{
			return {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		}
	}

	struct Window::Impl
	{
		static constexpr DWORD Style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;

		HWND handle = nullptr;
		bool destroying = false;
		bool closureRequested = false;
		bool closureDispatched = false;
		bool mouseInside = false;
		MessageHandler messageHandler;
		std::exception_ptr pendingException = nullptr;

		static Window::Impl *instance(HWND windowHandle) noexcept
		{
			return reinterpret_cast<Window::Impl *>(::GetWindowLongPtrW(windowHandle, GWLP_USERDATA));
		}

		static Window::Impl *bind(HWND windowHandle, LPARAM parameter) noexcept
		{
			auto *creation = reinterpret_cast<CREATESTRUCTW *>(parameter);
			auto *window = static_cast<Window::Impl *>(creation->lpCreateParams);
			if (window == nullptr)
			{
				return nullptr;
			}
			::SetLastError(ERROR_SUCCESS);
			const LONG_PTR previous = ::SetWindowLongPtrW(
				windowHandle,
				GWLP_USERDATA,
				reinterpret_cast<LONG_PTR>(window));
			if (previous == 0 && ::GetLastError() != ERROR_SUCCESS)
			{
				return nullptr;
			}
			window->handle = windowHandle;
			return window;
		}

		void trackMouseLeave()
		{
			TRACKMOUSEEVENT event{
				.cbSize = sizeof(TRACKMOUSEEVENT),
				.dwFlags = TME_LEAVE,
				.hwndTrack = handle};
			if (::TrackMouseEvent(&event) == FALSE)
			{
				throwLastError("TrackMouseEvent");
			}
		}

		std::optional<Event::Event> translate(UINT message, WPARAM wParam, LPARAM lParam)
		{
			switch (message)
			{
			case WM_MOVE:
				return Event::WindowMoved{};
			case WM_SIZE:
				return Event::WindowResized{
					.width = static_cast<std::uint32_t>(LOWORD(lParam)),
					.height = static_cast<std::uint32_t>(HIWORD(lParam))};
			case WM_SETFOCUS:
				return Event::WindowFocusGained{};
			case WM_KILLFOCUS:
				return Event::WindowFocusLost{};
			case WM_MOUSEMOVE:
				return Event::MouseMoved{.position = mousePosition(lParam)};
			case WM_MOUSELEAVE:
				mouseInside = false;
				return Event::MouseLeft{};
			case WM_MOUSEWHEEL:
			case WM_MOUSEHWHEEL:
			{
				const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
				const bool horizontal = message == WM_MOUSEHWHEEL;
				return Event::MouseWheelScrolled{
					.value = horizontal ? spk::Vector2(delta, 0.0f) : spk::Vector2(0.0f, delta)};
			}
			case WM_LBUTTONDOWN:
			case WM_RBUTTONDOWN:
			case WM_MBUTTONDOWN:
				::SetCapture(handle);
				return Event::MouseButtonPressed{.button = mouseButtonFromMessage(message)};
			case WM_LBUTTONUP:
			case WM_RBUTTONUP:
			case WM_MBUTTONUP:
				if ((wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) == 0)
				{
					::ReleaseCapture();
				}
				return Event::MouseButtonReleased{.button = mouseButtonFromMessage(message)};
			case WM_LBUTTONDBLCLK:
			case WM_RBUTTONDBLCLK:
			case WM_MBUTTONDBLCLK:
				::SetCapture(handle);
				return Event::MouseButtonDoubleClicked{.button = mouseButtonFromMessage(message)};
			case WM_KEYDOWN:
				return Event::KeyPressed{.key = keyFromMessage(wParam, lParam)};
			case WM_KEYUP:
				return Event::KeyReleased{.key = keyFromMessage(wParam, lParam)};
			case WM_SYSKEYDOWN:
				return Event::KeyPressed{.key = keyFromMessage(wParam, lParam)};
			case WM_SYSKEYUP:
				return Event::KeyReleased{.key = keyFromMessage(wParam, lParam)};
			case WM_CHAR:
				return Event::TextInput{.glyph = static_cast<char32_t>(wParam)};
			default:
				return std::nullopt;
			}
		}

		LRESULT process(HWND windowHandle, UINT message, WPARAM wParam, LPARAM lParam)
		{
			if (message == WM_CLOSE)
			{
				closureRequested = true;
				return 0;
			}
			if (message == WM_NCDESTROY)
			{
				destroying = true;
				::SetWindowLongPtrW(windowHandle, GWLP_USERDATA, 0);
				handle = nullptr;
				const LRESULT result = ::DefWindowProcW(windowHandle, message, wParam, lParam);
				destroying = false;
				return result;
			}

			if (message == WM_MOUSEMOVE && !mouseInside)
			{
				mouseInside = true;
				trackMouseLeave();
				if (messageHandler)
				{
					(void)messageHandler(Event::Event{Event::MouseEntered{}});
				}
			}

			if (auto event = translate(message, wParam, lParam))
			{
				const Event::Result result = messageHandler ? messageHandler(*event) : Event::Result::Default;
				if (result == Event::Result::Default || message == WM_SYSKEYDOWN || message == WM_SYSKEYUP)
				{
					return ::DefWindowProcW(windowHandle, message, wParam, lParam);
				}
				return 0;
			}

			return ::DefWindowProcW(windowHandle, message, wParam, lParam);
		}

		static LRESULT CALLBACK procedure(HWND windowHandle, UINT message, WPARAM wParam, LPARAM lParam) noexcept
		{
			Window::Impl *window = instance(windowHandle);
			if (message == WM_GETMINMAXINFO)
			{
				const LRESULT result = ::DefWindowProcW(windowHandle, message, wParam, lParam);
				RECT frame{};
				if (::AdjustWindowRectEx(&frame, Style, FALSE, 0))
				{
					auto *limits = reinterpret_cast<MINMAXINFO *>(lParam);
					limits->ptMinTrackSize = {frame.right - frame.left, frame.bottom - frame.top};
				}
				return result;
			}
			if (message == WM_NCCREATE)
			{
				window = bind(windowHandle, lParam);
			}
			if (window == nullptr)
			{
				return message == WM_NCCREATE ? FALSE : ::DefWindowProcW(windowHandle, message, wParam, lParam);
			}
			try
			{
				return window->process(windowHandle, message, wParam, lParam);
			} catch (...)
			{
				if (window->pendingException == nullptr)
				{
					window->pendingException = std::current_exception();
				}
				return 0;
			}
		}

		SIZE outerSize(const CreationInfo &info) const
		{
			RECT rectangle{
				.left = 0,
				.top = 0,
				.right = static_cast<LONG>(info.width),
				.bottom = static_cast<LONG>(info.height)};
			if (::AdjustWindowRectEx(&rectangle, Style, FALSE, 0) == FALSE)
			{
				throwLastError("AdjustWindowRectEx");
			}
			return {
				.cx = rectangle.right - rectangle.left,
				.cy = rectangle.bottom - rectangle.top};
		}
	};

	struct Window::Class::Impl
	{
		HINSTANCE instance = nullptr;
		std::wstring identifier;
		ATOM atom = 0;

		explicit Impl(std::string classIdentifier) :
			instance(::GetModuleHandleW(nullptr)),
			identifier(toWide(classIdentifier))
		{
			if (instance == nullptr)
			{
				throwLastError("GetModuleHandleW");
			}

			WNDCLASSEXW description{};
			description.cbSize = sizeof(description);
			description.style = CS_OWNDC | CS_DBLCLKS;
			description.lpfnWndProc = &Window::Impl::procedure;
			description.hInstance = instance;
			description.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
			description.lpszClassName = identifier.c_str();
			atom = ::RegisterClassExW(&description);
			if (atom == 0)
			{
				throwLastError("RegisterClassExW");
			}
		}

		~Impl()
		{
			if (atom != 0)
			{
				::UnregisterClassW(identifier.c_str(), instance);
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

	Window::~Window() = default;

	void Window::create(const Class &windowClass, const CreationInfo &info)
	{
		if (_impl->handle != nullptr)
		{
			throw std::logic_error("The kernel window is already created");
		}
		_impl->closureRequested = false;
		_impl->closureDispatched = false;
		_impl->destroying = false;
		_impl->mouseInside = false;
		_impl->messageHandler = info.messageHandler;

		const SIZE size = _impl->outerSize(info);
		const std::wstring title = toWide(info.title);
		const HWND handle = ::CreateWindowExW(
			0,
			windowClass._impl->identifier.c_str(),
			title.c_str(),
			Impl::Style,
			info.x,
			info.y,
			size.cx,
			size.cy,
			nullptr,
			nullptr,
			windowClass._impl->instance,
			_impl.get());
		if (handle == nullptr)
		{
			throwLastError("CreateWindowExW");
		}
		_impl->handle = handle;
		if (info.visible)
		{
			::ShowWindow(handle, SW_SHOW);
		}
	}

	void Window::destroy()
	{
		if (_impl->handle == nullptr || _impl->destroying)
		{
			return;
		}
		_impl->destroying = true;
		if (::DestroyWindow(_impl->handle) == FALSE)
		{
			_impl->destroying = false;
			throwLastError("DestroyWindow");
		}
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
		return reinterpret_cast<std::uintptr_t>(_impl->handle);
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
		if (_impl->handle == nullptr)
		{
			throw std::logic_error("Cannot position the cursor for an uninitialized window");
		}
		POINT screenPosition{position.x, position.y};
		if (::ClientToScreen(_impl->handle, &screenPosition) == FALSE)
		{
			throwLastError("ClientToScreen");
		}
		if (::SetCursorPos(screenPosition.x, screenPosition.y) == FALSE)
		{
			throwLastError("SetCursorPos");
		}
	}

	spk::Rect2D Window::geometry() const
	{
		if (_impl->handle == nullptr)
		{
			throw std::logic_error("Cannot retrieve the geometry of an uninitialized window");
		}
		RECT area{};
		if (::GetClientRect(_impl->handle, &area) == FALSE)
		{
			throwLastError("GetClientRect");
		}
		return spk::Rect2D{
			.anchor = {static_cast<int>(area.left), static_cast<int>(area.top)},
			.size = {
				static_cast<std::uint32_t>(area.right - area.left),
				static_cast<std::uint32_t>(area.bottom - area.top)}};
	}
}
