#include <gtest/gtest.h>

#include <atomic>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "platform/window.hpp"

namespace
{
	std::string uniqueIdentifier(std::string_view prefix)
	{
		static std::atomic_uint64_t counter = 0;
		return std::string(prefix) + std::to_string(counter.fetch_add(1));
	}

	spk::Platform::Window::CreationInfo info(std::string title = "Sparkle platform window")
	{
		spk::Platform::Window::CreationInfo result;
		result.title = std::move(title);
		result.x = 40;
		result.y = 50;
		result.width = 320;
		result.height = 180;
		result.visible = false;
		return result;
	}
}

static_assert(!std::is_copy_constructible_v<spk::Platform::Window>);
static_assert(!std::is_move_constructible_v<spk::Platform::Window>);
static_assert(!std::is_copy_assignable_v<spk::Platform::Window>);
static_assert(!std::is_move_assignable_v<spk::Platform::Window>);

TEST(PlatformWindowTest, StandardUsageCreatesDestroysAndRecreates)
{
	spk::Platform::Window::Class windowClass(uniqueIdentifier("Sparkle_PlatformWindow_"));
	spk::Platform::Window window;
	auto creation = info();
	int callbackCount = 0;
	creation.messageHandler = [&](const spk::Platform::WindowEvent &) {
		++callbackCount;
	};

	window.create(windowClass, creation);
	ASSERT_NE(window.handle(), 0u);
	EXPECT_NO_THROW(window.rethrowPendingException());

	const spk::Rect2D geometry = window.geometry();
	EXPECT_EQ(geometry.size.x, creation.width);
	EXPECT_EQ(geometry.size.y, creation.height);
	EXPECT_FALSE(window.consumeClosureRequest());
	EXPECT_FALSE(window.consumeClosureRequest());

	window.destroy();
	EXPECT_EQ(window.handle(), 0u);

	window.create(windowClass, creation);
	EXPECT_NE(window.handle(), 0u);
	window.destroy();
	EXPECT_EQ(callbackCount, 0);
}

TEST(PlatformWindowTest, VisibleAndHiddenCreationAreBothSupported)
{
	spk::Platform::Window::Class windowClass(uniqueIdentifier("Sparkle_PlatformVisibility_"));
	spk::Platform::Window window;
	auto hidden = info();
	hidden.visible = false;
	EXPECT_NO_THROW(window.create(windowClass, hidden));
	EXPECT_NE(window.handle(), 0u);
	window.destroy();

	auto visible = info();
	visible.visible = true;
	EXPECT_NO_THROW(window.create(windowClass, visible));
	EXPECT_NE(window.handle(), 0u);
	window.destroy();
}

TEST(PlatformWindowTest, NegativePositionIsAccepted)
{
	spk::Platform::Window::Class windowClass(uniqueIdentifier("Sparkle_PlatformNegative_"));
	spk::Platform::Window window;
	auto creation = info();
	creation.x = -400;
	creation.y = -300;
	EXPECT_NO_THROW(window.create(windowClass, creation));
	ASSERT_NE(window.handle(), 0u);
	window.destroy();
}

TEST(PlatformWindowTest, DestroyIsIdempotent)
{
	spk::Platform::Window::Class windowClass(uniqueIdentifier("Sparkle_PlatformIdempotent_"));
	spk::Platform::Window window;
	window.create(windowClass, info());
	EXPECT_NO_THROW(window.destroy());
	EXPECT_EQ(window.handle(), 0u);
	EXPECT_NO_THROW(window.destroy());
	EXPECT_EQ(window.handle(), 0u);
}

TEST(PlatformWindowTest, ClassOutlivesWindowHandle)
{
	spk::Platform::Window::Class windowClass(uniqueIdentifier("Sparkle_PlatformLifetime_"));
	{
		spk::Platform::Window window;
		window.create(windowClass, info());
		ASSERT_NE(window.handle(), 0u);
		window.destroy();
	}

	spk::Platform::Window second;
	EXPECT_NO_THROW(second.create(windowClass, info()));
	second.destroy();
}

TEST(PlatformWindowTest, CreatingAlreadyCreatedWindowThrowsLogicError)
{
	spk::Platform::Window::Class windowClass(uniqueIdentifier("Sparkle_PlatformDoubleCreate_"));
	spk::Platform::Window window;
	window.create(windowClass, info());
	EXPECT_THROW(window.create(windowClass, info()), std::logic_error);
	window.destroy();
}

TEST(PlatformWindowTest, GeometryBeforeCreationThrowsLogicError)
{
	spk::Platform::Window window;
	EXPECT_THROW((void)window.geometry(), std::logic_error);
}
