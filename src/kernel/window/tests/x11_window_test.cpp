#include <gtest/gtest.h>

#include <X11/Xlib.h>

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>

#include "kernel/window_types.hpp"
#include "kernel/event/message_queue.hpp"
#include "kernel/window.hpp"
#include "kernel/window/x11/window_internal.hpp"

namespace
{
	[[nodiscard]] std::string uniqueIdentifier(const char *prefix)
	{
		static int counter = 0;
		return std::string(prefix) + std::to_string(++counter);
	}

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
	Display *display = spk::Kernel::Platform::ensureDisplay();
	ASSERT_NE(display, nullptr);
	const Atom netWmName = ::XInternAtom(display, "_NET_WM_NAME", False);
	const Atom utf8String = ::XInternAtom(display, "UTF8_STRING", False);
	const std::string title = "Fen\xC3\xAAtre \xE2\x98\x85";

	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_UnicodeTitle_"));
	spk::Kernel::Window window;
	auto creation = hiddenWindowInfo(title);
	window.create(windowClass, creation);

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
	EXPECT_EQ(status, Success);
	EXPECT_EQ(actualType, utf8String);
	EXPECT_EQ(actualFormat, 8);
	ASSERT_NE(data, nullptr);
	EXPECT_EQ(std::string(reinterpret_cast<const char *>(data), itemCount), title);
	if (data != nullptr)
	{
		::XFree(data);
	}
	window.destroy();
}

TEST(WindowTest, DeleteWindowMessageRequestsClosure)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	Display *display = spk::Kernel::Platform::ensureDisplay();
	ASSERT_NE(display, nullptr);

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
	::XSync(display, False);

	spk::Kernel::MessageQueue::dispatchPending();
	EXPECT_TRUE(window.consumeClosureRequest());
	EXPECT_FALSE(window.consumeClosureRequest());
	window.destroy();
}
