#include <gtest/gtest.h>

#include <X11/Xlib.h>

#include <chrono>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

#include "kernel/event/event.hpp"
#include "kernel/event/message_queue.hpp"
#include "kernel/window.hpp"

namespace
{
	[[nodiscard]] std::string uniqueIdentifier(const char *prefix)
	{
		static int counter = 0;
		return std::string(prefix) + std::to_string(++counter);
	}

	class DisplayConnection
	{
	private:
		Display *_display = nullptr;

	public:
		DisplayConnection()
		{
			_display = ::XOpenDisplay(nullptr);
		}

		DisplayConnection(const DisplayConnection &) = delete;
		DisplayConnection &operator=(const DisplayConnection &) = delete;

		~DisplayConnection()
		{
			if (_display != nullptr)
			{
				::XCloseDisplay(_display);
			}
		}

		[[nodiscard]] Display *get() const noexcept
		{
			return _display;
		}
	};

	bool hasDisplay()
	{
		return std::getenv("DISPLAY") != nullptr;
	}

	[[nodiscard]] spk::Kernel::Window::CreationInfo hiddenWindowInfo(std::string title = "Sparkle window")
	{
		spk::Kernel::Window::CreationInfo info;
		info.title = std::move(title);
		info.x = 40;
		info.y = 50;
		info.width = 320;
		info.height = 180;
		info.visible = false;
		return info;
	}
}

TEST(WindowTest, StandardUsage)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_Window_"));
	spk::Kernel::Window window;
	window.create(windowClass, hiddenWindowInfo());
	ASSERT_NE(window.nativeHandle(), 0u);
	const spk::Rect2D geometry = window.geometry();
	EXPECT_EQ(geometry.size.x, 320u);
	EXPECT_EQ(geometry.size.y, 180u);
	EXPECT_FALSE(window.consumeClosureRequest());
	window.destroy();
	EXPECT_EQ(window.nativeHandle(), 0u);
	window.create(windowClass, hiddenWindowInfo());
	EXPECT_NE(window.nativeHandle(), 0u);
	window.destroy();
}

TEST(WindowTest, CreateTwiceThrowsLogicError)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_DoubleCreate_"));
	spk::Kernel::Window window;
	window.create(windowClass, hiddenWindowInfo());
	EXPECT_THROW(window.create(windowClass, hiddenWindowInfo()), std::logic_error);
	window.destroy();
}

TEST(WindowTest, DestroyIsIdempotent)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_IdempotentDestroy_"));
	spk::Kernel::Window window;
	window.create(windowClass, hiddenWindowInfo());
	EXPECT_NO_THROW(window.destroy());
	EXPECT_NO_THROW(window.destroy());
	EXPECT_EQ(window.nativeHandle(), 0u);
}

TEST(WindowTest, MinimumNonZeroDimensionsAreSupported)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_MinSize_"));
	spk::Kernel::Window window;
	auto creation = hiddenWindowInfo();
	creation.width = 1;
	creation.height = 1;
	window.create(windowClass, creation);
	EXPECT_EQ(window.geometry().size.x, 1u);
	EXPECT_EQ(window.geometry().size.y, 1u);
	window.destroy();
}

TEST(WindowTest, VisibleCreationWorks)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_Visible_"));
	spk::Kernel::Window window;
	auto creation = hiddenWindowInfo();
	creation.visible = true;
	window.create(windowClass, creation);
	ASSERT_NE(window.nativeHandle(), 0u);
	window.destroy();
}

TEST(WindowTest, UnicodeTitleIsExposedAsNetWmName)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	DisplayConnection connection;
	ASSERT_NE(connection.get(), nullptr);
	Display *display = connection.get();
	const Atom netWmName = ::XInternAtom(display, "_NET_WM_NAME", False);
	const Atom utf8String = ::XInternAtom(display, "UTF8_STRING", False);
	const std::string title = "Fen\xC3\xAAtre \xE2\x98\x85";

	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_UnicodeTitle_"));
	spk::Kernel::Window window;
	auto creation = hiddenWindowInfo(title);
	window.create(windowClass, creation);

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
	bool matched = false;
	while (std::chrono::steady_clock::now() < deadline && !matched)
	{
		Atom actualType = None;
		int actualFormat = 0;
		unsigned long itemCount = 0;
		unsigned long bytesAfter = 0;
		unsigned char *data = nullptr;
		const int status = ::XGetWindowProperty(
			display,
			static_cast<::Window>(window.nativeHandle()),
			netWmName,
			0,
			1024,
			False,
			utf8String,
			&actualType,
			&actualFormat,
			&itemCount,
			&bytesAfter,
			&data);
		if (status == Success && actualType == utf8String && actualFormat == 8 && data != nullptr)
		{
			matched = std::string(reinterpret_cast<const char *>(data), itemCount) == title;
		}
		if (data != nullptr)
		{
			::XFree(data);
		}
		if (!matched)
		{
			std::this_thread::yield();
		}
	}
	window.destroy();
	EXPECT_TRUE(matched);
}

TEST(WindowTest, DeleteWindowMessageRequestsClosure)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	DisplayConnection connection;
	ASSERT_NE(connection.get(), nullptr);
	Display *display = connection.get();

	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_DeleteWindow_"));
	spk::Kernel::Window window;
	window.create(windowClass, hiddenWindowInfo());

	XEvent event{};
	event.xclient.type = ClientMessage;
	event.xclient.window = static_cast<::Window>(window.nativeHandle());
	event.xclient.message_type = ::XInternAtom(display, "WM_PROTOCOLS", False);
	event.xclient.format = 32;
	event.xclient.data.l[0] = static_cast<long>(::XInternAtom(display, "WM_DELETE_WINDOW", False));
	event.xclient.data.l[1] = CurrentTime;
	ASSERT_TRUE(::XSendEvent(display, static_cast<::Window>(window.nativeHandle()), False, NoEventMask, &event) != 0);
	::XFlush(display);

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
	bool closureRequested = false;
	while (std::chrono::steady_clock::now() < deadline && !closureRequested)
	{
		spk::Kernel::MessageQueue::dispatchPending();
		closureRequested = window.consumeClosureRequest();
		if (!closureRequested)
		{
			std::this_thread::yield();
		}
	}
	EXPECT_TRUE(closureRequested);
	EXPECT_FALSE(window.consumeClosureRequest());
	window.destroy();
}
