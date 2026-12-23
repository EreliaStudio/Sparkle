#include <gtest/gtest.h>

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>

#include "kernel/event/event.hpp"
#include "kernel/window.hpp"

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
