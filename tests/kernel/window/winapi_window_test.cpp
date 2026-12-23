#include <gtest/gtest.h>

#include <Windows.h>

#include <atomic>
#include <cstdlib>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <system_error>
#include <variant>

#include "kernel/event/event.hpp"
#include "kernel/window/window.hpp"

namespace
{
	std::string uniqueIdentifier(std::string_view prefix)
	{
		static std::atomic_uint64_t counter = 0;
		return std::string(prefix) + std::to_string(::GetCurrentProcessId()) + "_" +
			   std::to_string(::GetTickCount64()) + "_" + std::to_string(counter.fetch_add(1));
	}

	bool contains(std::string_view text, std::string_view fragment)
	{
		return text.find(fragment) != std::string_view::npos;
	}

	spk::Kernel::Window::CreationInfo info(std::string title = "Sparkle window")
	{
		spk::Kernel::Window::CreationInfo result;
		result.title = std::move(title);
		result.x = 40;
		result.y = 50;
		result.width = 320;
		result.height = 180;
		result.visible = false;
		return result;
	}

	HWND handle(const spk::Kernel::Window &window)
	{
		return reinterpret_cast<HWND>(window.nativeHandle());
	}
}

TEST(WindowTest, StandardUsage)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_Window_"));
	spk::Kernel::Window window;
	int resizeCount = 0;
	auto creation = info();
	creation.messageHandler = [&](const spk::Kernel::Event::Event &event) -> spk::Kernel::Event::Result {
		if (const auto *resized = std::get_if<spk::Kernel::Event::WindowResized>(&event))
		{
			++resizeCount;
			EXPECT_EQ(resized->width, 640u);
			EXPECT_EQ(resized->height, 360u);
		}
		return spk::Kernel::Event::Result::Handled;
	};

	window.create(windowClass, creation);
	ASSERT_NE(handle(window), nullptr);
	EXPECT_FALSE(::IsWindowVisible(handle(window)));

	const spk::Rect2D geometry = window.geometry();
	EXPECT_EQ(geometry.size.x, creation.width);
	EXPECT_EQ(geometry.size.y, creation.height);
	::SendMessageW(handle(window), WM_SIZE, SIZE_RESTORED, MAKELPARAM(640, 360));
	EXPECT_EQ(resizeCount, 1);

	EXPECT_FALSE(window.consumeClosureRequest());
	::SendMessageW(handle(window), WM_CLOSE, 0, 0);
	EXPECT_TRUE(window.consumeClosureRequest());
	EXPECT_FALSE(window.consumeClosureRequest());
	EXPECT_NE(handle(window), nullptr);

	window.destroy();
	EXPECT_EQ(handle(window), nullptr);

	window.create(windowClass, creation);
	EXPECT_NE(handle(window), nullptr);
	window.destroy();
}

TEST(WindowTest, VisibleAndHiddenCreationRespectVisibilityFlag)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_Visibility_"));
	spk::Kernel::Window window;
	auto hidden = info();
	hidden.visible = false;
	window.create(windowClass, hidden);
	EXPECT_FALSE(::IsWindowVisible(handle(window)));
	window.destroy();

	auto visible = info();
	visible.visible = true;
	window.create(windowClass, visible);
	EXPECT_TRUE(::IsWindowVisible(handle(window)));
	window.destroy();
}

TEST(WindowTest, ZeroClientDimensionsAreSupported)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_ZeroSize_"));
	spk::Kernel::Window window;
	auto creation = info();
	creation.width = 0;
	creation.height = 0;
	window.create(windowClass, creation);
	const spk::Rect2D geometry = window.geometry();
	EXPECT_EQ(geometry.size.x, 0u);
	EXPECT_EQ(geometry.size.y, 0u);
	window.destroy();
}

TEST(WindowTest, MinimumNonZeroClientDimensionsAreSupported)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_MinSize_"));
	spk::Kernel::Window window;
	auto creation = info();
	creation.width = 1;
	creation.height = 1;
	window.create(windowClass, creation);
	const spk::Rect2D geometry = window.geometry();
	EXPECT_EQ(geometry.size.x, 1u);
	EXPECT_EQ(geometry.size.y, 1u);
	window.destroy();
}

TEST(WindowTest, NegativePositionIsAccepted)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_NegativePosition_"));
	spk::Kernel::Window window;
	auto creation = info();
	creation.x = -400;
	creation.y = -300;
	EXPECT_NO_THROW(window.create(windowClass, creation));
	RECT rectangle{};
	ASSERT_TRUE(::GetWindowRect(handle(window), &rectangle));
	EXPECT_LT(rectangle.left, 0);
	EXPECT_LT(rectangle.top, 0);
	window.destroy();
}

TEST(WindowTest, UnicodeTitleIsConvertedToWideText)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_UnicodeTitle_"));
	spk::Kernel::Window window;
	auto creation = info("Fen\xC3\xAAtre \xE2\x98\x85");
	window.create(windowClass, creation);

	wchar_t buffer[128]{};
	const int length = ::GetWindowTextW(handle(window), buffer, static_cast<int>(std::size(buffer)));
	ASSERT_GT(length, 0);
	EXPECT_EQ(std::wstring(buffer, static_cast<std::size_t>(length)), L"Fen\u00EAtre \u2605");
	window.destroy();
}

TEST(WindowTest, CallbackExceptionIsCapturedAndRethrown)
{
	// Keep regressions at the native exception boundary isolated in a subprocess.
	EXPECT_EXIT(
		{
			spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_CallbackException_"));
			spk::Kernel::Window window;
			auto creation = info();
			int callbackCount = 0;
			creation.messageHandler = [&](const spk::Kernel::Event::Event &) -> spk::Kernel::Event::Result {
				throw std::runtime_error(++callbackCount == 1 ? "callback exploded" : "second callback exploded");
			};
			window.create(windowClass, creation);
			(void)::SendMessageW(handle(window), WM_SIZE, 0, 0);
			(void)::SendMessageW(handle(window), WM_SIZE, 0, 0);

			try
			{
				window.rethrowPendingException();
			} catch (const std::runtime_error &exception)
			{
				const bool firstExceptionPreserved = std::string_view(exception.what()) == "callback exploded";
				window.rethrowPendingException();
				window.destroy();
				std::exit(firstExceptionPreserved && callbackCount == 2 && handle(window) == nullptr ? 0 : 2);
			} catch (...)
			{
				std::exit(2);
			}
			std::exit(1);
		},
		::testing::ExitedWithCode(0),
		"");
}

TEST(WindowTest, DestroyIsIdempotent)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_IdempotentDestroy_"));
	spk::Kernel::Window window;
	window.create(windowClass, info());
	EXPECT_NO_THROW(window.destroy());
	EXPECT_EQ(handle(window), nullptr);
	EXPECT_NO_THROW(window.destroy());
	EXPECT_EQ(handle(window), nullptr);
}

TEST(WindowTest, CreateTwiceThrowsLogicError)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_DoubleCreate_"));
	spk::Kernel::Window window;
	window.create(windowClass, info());
	EXPECT_THROW(window.create(windowClass, info()), std::logic_error);
	window.destroy();
}

TEST(WindowTest, InvalidUtf8TitleReportsSystemError)
{
	spk::Kernel::Window::Class windowClass(uniqueIdentifier("Sparkle_InvalidUtf8_"));
	spk::Kernel::Window window;
	auto creation = info();
	creation.title = std::string("\xFF\xFE", 2);
	try
	{
		window.create(windowClass, creation);
		FAIL() << "Expected std::system_error";
	} catch (const std::system_error &exception)
	{
		EXPECT_TRUE(contains(exception.what(), "MultiByteToWideChar"));
	}
}
