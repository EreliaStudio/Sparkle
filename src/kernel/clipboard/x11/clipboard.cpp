#include "kernel/clipboard.hpp"

#include <X11/Xatom.h>
#include <X11/Xlib.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <cerrno>

namespace spk::Clipboard
{
	namespace
	{
		[[nodiscard]] std::string encodeUtf8(const Text &text)
		{
			std::string result;
			result.reserve(text.size());
			for (char32_t value : text)
			{
				if (value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF))
				{
					value = 0xFFFD;
				}
				if (value <= 0x7F)
				{
					result.push_back(static_cast<char>(value));
				}
				else if (value <= 0x7FF)
				{
					result.push_back(static_cast<char>(0xC0 | (value >> 6)));
					result.push_back(static_cast<char>(0x80 | (value & 0x3F)));
				}
				else if (value <= 0xFFFF)
				{
					result.push_back(static_cast<char>(0xE0 | (value >> 12)));
					result.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
					result.push_back(static_cast<char>(0x80 | (value & 0x3F)));
				}
				else
				{
					result.push_back(static_cast<char>(0xF0 | (value >> 18)));
					result.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3F)));
					result.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
					result.push_back(static_cast<char>(0x80 | (value & 0x3F)));
				}
			}
			return result;
		}

		[[nodiscard]] Text decodeUtf8(std::string_view bytes)
		{
			Text result;
			std::size_t index = 0;
			while (index < bytes.size())
			{
				const auto first = static_cast<unsigned char>(bytes[index]);
				if (first < 0x80)
				{
					result.push_back(static_cast<char32_t>(first));
					++index;
					continue;
				}
				int continuation = 0;
				char32_t value = 0;
				if ((first & 0xE0) == 0xC0)
				{
					value = first & 0x1F;
					continuation = 1;
				}
				else if ((first & 0xF0) == 0xE0)
				{
					value = first & 0x0F;
					continuation = 2;
				}
				else if ((first & 0xF8) == 0xF0)
				{
					value = first & 0x07;
					continuation = 3;
				}
				else
				{
					result.push_back(0xFFFD);
					++index;
					continue;
				}
				if (index + static_cast<std::size_t>(continuation) >= bytes.size())
				{
					result.push_back(0xFFFD);
					break;
				}
				bool valid = true;
				for (int part = 1; part <= continuation; ++part)
				{
					const auto next = static_cast<unsigned char>(bytes[index + static_cast<std::size_t>(part)]);
					if ((next & 0xC0) != 0x80)
					{
						valid = false;
						break;
					}
					value = (value << 6) | (next & 0x3F);
				}
				if (!valid || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF))
				{
					result.push_back(0xFFFD);
				}
				else
				{
					result.push_back(value);
				}
				index += static_cast<std::size_t>(continuation) + 1;
			}
			return result;
		}

		void drainDescriptor(int descriptor) noexcept
		{
			std::uint64_t value = 0;
			while (true)
			{
				const ssize_t result = ::read(descriptor, &value, sizeof(value));
				if (result >= 0)
				{
					return;
				}
				if (errno == EINTR)
				{
					continue;
				}
				return;
			}
		}

		std::once_flag clipboardX11Once;

		void ensureClipboardX11()
		{
			std::call_once(clipboardX11Once, [] {
				XInitThreads();
			});
		}

		class SystemBackend final : public Backend
		{
		private:
			Display *_ownerDisplay = nullptr;
			::Window _ownerWindow = 0;
			Atom _clipboardAtom = None;
			Atom _utf8Atom = None;
			Atom _targetsAtom = None;
			std::thread _ownerThread;
			std::atomic<int> _wakeDescriptor{-1};

			std::mutex _ownerMutex;
			mutable std::mutex _mutex;
			std::condition_variable _readyCondition;
			Text _text;
			bool _pending = false;
			bool _owned = false;
			bool _ready = false;
			bool _failed = false;
			bool _stopping = false;

			void _handleSelectionRequest(const XSelectionRequestEvent &request) noexcept
			{
				XEvent response{};
				response.xselection.type = SelectionNotify;
				response.xselection.requestor = request.requestor;
				response.xselection.selection = request.selection;
				response.xselection.target = request.target;
				response.xselection.property = None;
				response.xselection.time = request.time;

				const Atom property = request.property != None ? request.property : request.target;
				if (request.target == _targetsAtom)
				{
					const Atom targets[] = {_targetsAtom, _utf8Atom, XA_STRING};
					::XChangeProperty(
						_ownerDisplay,
						request.requestor,
						property,
						XA_ATOM,
						32,
						PropModeReplace,
						reinterpret_cast<const unsigned char *>(targets),
						3);
					response.xselection.property = property;
				}
				else if (request.target == _utf8Atom || request.target == XA_STRING)
				{
					std::string encoded;
					{
						const std::scoped_lock lock(_mutex);
						encoded = encodeUtf8(_text);
					}
					::XChangeProperty(
						_ownerDisplay,
						request.requestor,
						property,
						request.target,
						8,
						PropModeReplace,
						reinterpret_cast<const unsigned char *>(encoded.data()),
						static_cast<int>(encoded.size()));
					response.xselection.property = property;
				}
				::XSendEvent(_ownerDisplay, request.requestor, False, 0, &response);
				::XFlush(_ownerDisplay);
			}

			void _runOwner() noexcept
			{
				ensureClipboardX11();
				Display *display = ::XOpenDisplay(nullptr);
				if (display == nullptr)
				{
					{
						const std::scoped_lock lock(_mutex);
						_failed = true;
						_ready = true;
					}
					_readyCondition.notify_all();
					return;
				}
				_ownerDisplay = display;
				const int screen = DefaultScreen(display);
				_ownerWindow = ::XCreateSimpleWindow(
					display,
					RootWindow(display, screen),
					0,
					0,
					1,
					1,
					0,
					BlackPixel(display, screen),
					WhitePixel(display, screen));
				::XSelectInput(display, _ownerWindow, PropertyChangeMask | StructureNotifyMask);
				_clipboardAtom = ::XInternAtom(display, "CLIPBOARD", False);
				_utf8Atom = ::XInternAtom(display, "UTF8_STRING", False);
				_targetsAtom = ::XInternAtom(display, "TARGETS", False);
				const int wakeDescriptor = static_cast<int>(_wakeDescriptor.load());
				{
					const std::scoped_lock lock(_mutex);
					_ready = true;
				}
				_readyCondition.notify_all();

				while (true)
				{
					while (::XPending(display) > 0)
					{
						XEvent event{};
						::XNextEvent(display, &event);
						if (event.type == SelectionRequest)
						{
							_handleSelectionRequest(event.xselectionrequest);
						}
						else if (event.type == SelectionClear)
						{
							const std::scoped_lock lock(_mutex);
							_owned = false;
						}
					}

					bool shouldStop = false;
					{
						const std::scoped_lock lock(_mutex);
						shouldStop = _stopping;
					}
					if (shouldStop)
					{
						break;
					}

					pollfd descriptors[2]{};
					nfds_t count = 0;
					descriptors[count++] = pollfd{.fd = ConnectionNumber(display), .events = POLLIN, .revents = 0};
					if (wakeDescriptor >= 0)
					{
						descriptors[count++] = pollfd{.fd = wakeDescriptor, .events = POLLIN, .revents = 0};
					}
					const int ready = ::poll(descriptors, count, -1);
					if (ready < 0)
					{
						if (errno == EINTR)
						{
							continue;
						}
						break;
					}
					if (wakeDescriptor >= 0 && (descriptors[count - 1].revents & POLLIN) != 0)
					{
						drainDescriptor(wakeDescriptor);
						bool pending = false;
						{
							const std::scoped_lock lock(_mutex);
							pending = _pending;
							_pending = false;
						}
						if (pending)
						{
							::XSetSelectionOwner(display, _clipboardAtom, _ownerWindow, CurrentTime);
							::XFlush(display);
							const std::scoped_lock lock(_mutex);
							_owned = true;
						}
					}
				}

				if (_ownerWindow != 0)
				{
					::XDestroyWindow(display, _ownerWindow);
					_ownerWindow = 0;
				}
				::XCloseDisplay(display);
				_ownerDisplay = nullptr;
			}

			[[nodiscard]] bool _ensureOwner()
			{
				const std::scoped_lock ownerLock(_ownerMutex);
				if (!_ownerThread.joinable())
				{
					const int descriptor = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
					if (descriptor < 0)
					{
						return false;
					}
					_wakeDescriptor.store(descriptor);
					{
						const std::scoped_lock lock(_mutex);
						_ready = false;
						_failed = false;
					}
					_ownerThread = std::thread([this] {
						_runOwner();
					});
				}
				std::unique_lock lock(_mutex);
				_readyCondition.wait(lock, [this] {
					return _ready || _failed;
				});
				return !_failed;
			}

			void _wakeOwner() noexcept
			{
				const int descriptor = _wakeDescriptor.load();
				if (descriptor < 0)
				{
					return;
				}
				constexpr std::uint64_t value = 1;
				ssize_t result = 0;
				do
				{
					result = ::write(descriptor, &value, sizeof(value));
				} while (result < 0 && errno == EINTR);
			}

			[[nodiscard]] std::optional<Text> _readExternal() const
			{
				ensureClipboardX11();
				Display *display = ::XOpenDisplay(nullptr);
				if (display == nullptr)
				{
					return std::nullopt;
				}
				const int screen = DefaultScreen(display);
				const ::Window window = ::XCreateSimpleWindow(
					display,
					RootWindow(display, screen),
					0,
					0,
					1,
					1,
					0,
					BlackPixel(display, screen),
					WhitePixel(display, screen));
				const Atom clipboard = ::XInternAtom(display, "CLIPBOARD", False);
				const Atom utf8 = ::XInternAtom(display, "UTF8_STRING", False);
				const Atom property = ::XInternAtom(display, "SPK_CLIPBOARD", False);
				::XConvertSelection(display, clipboard, utf8, property, window, CurrentTime);
				::XFlush(display);

				const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
				XSelectionEvent selection{};
				bool received = false;
				while (!received && std::chrono::steady_clock::now() < deadline)
				{
					while (::XPending(display) > 0)
					{
						XEvent event{};
						::XNextEvent(display, &event);
						if (event.type == SelectionNotify)
						{
							selection = event.xselection;
							received = true;
							break;
						}
					}
					if (received)
					{
						break;
					}
					const auto remaining = deadline - std::chrono::steady_clock::now();
					const long long remainingMilliseconds =
						std::chrono::duration_cast<std::chrono::milliseconds>(remaining).count();
					const int timeout = static_cast<int>(std::clamp(remainingMilliseconds, 0LL, 50LL));
					pollfd descriptor{.fd = ConnectionNumber(display), .events = POLLIN, .revents = 0};
					const int result = ::poll(&descriptor, 1, timeout);
					if (result < 0 && errno != EINTR)
					{
						break;
					}
				}

				std::optional<Text> result;
				if (received && selection.property != None)
				{
					Atom actualType = None;
					int actualFormat = 0;
					unsigned long itemCount = 0;
					unsigned long remaining = 0;
					unsigned char *data = nullptr;
					if (::XGetWindowProperty(
							display,
							window,
							selection.property,
							0,
							1024 * 1024,
							False,
							AnyPropertyType,
							&actualType,
							&actualFormat,
							&itemCount,
							&remaining,
							&data) == Success &&
						data != nullptr)
					{
						if (actualFormat == 8 && itemCount > 0)
						{
							result = decodeUtf8(std::string_view(
								reinterpret_cast<const char *>(data),
								static_cast<std::size_t>(itemCount)));
						}
						else if (actualFormat == 8)
						{
							result = Text{};
						}
						::XFree(data);
					}
					::XDeleteProperty(display, window, selection.property);
				}
				::XDestroyWindow(display, window);
				::XCloseDisplay(display);
				return result;
			}

		public:
			~SystemBackend() override
			{
				int descriptor = -1;
				{
					const std::scoped_lock lock(_mutex);
					_stopping = true;
					descriptor = _wakeDescriptor.load();
				}
				if (descriptor >= 0)
				{
					_wakeOwner();
				}
				if (_ownerThread.joinable())
				{
					_ownerThread.join();
				}
				descriptor = _wakeDescriptor.exchange(-1);
				if (descriptor >= 0)
				{
					::close(descriptor);
				}
			}

			[[nodiscard]] bool hasText() const override
			{
				{
					const std::scoped_lock lock(_mutex);
					if (_owned)
					{
						return true;
					}
				}
				return _readExternal().has_value();
			}

			[[nodiscard]] std::optional<Text> readText() const override
			{
				{
					const std::scoped_lock lock(_mutex);
					if (_owned)
					{
						return _text;
					}
				}
				return _readExternal();
			}

			bool writeText(const Text &text) override
			{
				if (!_ensureOwner())
				{
					return false;
				}
				{
					const std::scoped_lock lock(_mutex);
					_text = text;
					_pending = true;
					_owned = true;
				}
				_wakeOwner();
				return true;
			}
		};
	}

	Backend &systemBackend() noexcept
	{
		static SystemBackend backend;
		return backend;
	}

	bool hasText()
	{
		return systemBackend().hasText();
	}

	std::optional<Text> readText()
	{
		return systemBackend().readText();
	}

	bool writeText(const Text &text)
	{
		return systemBackend().writeText(text);
	}
}
