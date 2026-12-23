#include <gtest/gtest.h>

#ifdef _WIN32
#	include <Windows.h>
#endif

#include <atomic>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

#include "platform/window.hpp"

namespace
{
	std::string uniqueIdentifier(std::string_view prefix)
	{
		static std::atomic_uint64_t counter = 0;
		return std::string(prefix) + std::to_string(counter.fetch_add(1));
	}

	bool contains(std::string_view text, std::string_view fragment)
	{
		return text.find(fragment) != std::string_view::npos;
	}

	spk::Platform::Window::CreationInfo hiddenWindowInfo()
	{
		spk::Platform::Window::CreationInfo info;
		info.title = "WindowClassTest";
		info.width = 160;
		info.height = 90;
		info.visible = false;
		return info;
	}
}

static_assert(!std::is_copy_constructible_v<spk::Platform::Window::Class>);
static_assert(!std::is_move_constructible_v<spk::Platform::Window::Class>);
static_assert(!std::is_copy_assignable_v<spk::Platform::Window::Class>);
static_assert(!std::is_move_assignable_v<spk::Platform::Window::Class>);

TEST(WindowClassTest, StandardUsageRegistersCreatesAndReleasesClass)
{
	const std::string identifier = uniqueIdentifier("Sparkle_WindowClass_");
	{
		spk::Platform::Window::Class windowClass(identifier);
		spk::Platform::Window window;
		window.create(windowClass, hiddenWindowInfo());
		ASSERT_NE(window.handle(), 0u);
		window.destroy();
	}

	EXPECT_NO_THROW({ spk::Platform::Window::Class reused(identifier); });
}

TEST(WindowClassTest, UnicodeIdentifierCanCreateWindow)
{
	const std::string identifier = uniqueIdentifier("Sparkle_Classe_") + "_\xC3\xA9\xC3\xA7";
	spk::Platform::Window::Class windowClass(identifier);
	spk::Platform::Window window;
	EXPECT_NO_THROW(window.create(windowClass, hiddenWindowInfo()));
	ASSERT_NE(window.handle(), 0u);
	window.destroy();
}

TEST(WindowClassTest, LongIdentifierCanCreateWindow)
{
	std::string identifier = uniqueIdentifier("Sparkle_LongClass_");
	identifier.append(160, 'x');

	spk::Platform::Window::Class windowClass(identifier);
	spk::Platform::Window window;
	EXPECT_NO_THROW(window.create(windowClass, hiddenWindowInfo()));
	ASSERT_NE(window.handle(), 0u);
	window.destroy();
}

#ifdef _WIN32
TEST(WindowClassTest, DuplicateRegistrationReportsWin32Error)
{
	const std::string identifier = uniqueIdentifier("Sparkle_Duplicate_");
	spk::Platform::Window::Class first(identifier);

	try
	{
		spk::Platform::Window::Class second(identifier);
		FAIL() << "Expected std::system_error";
	} catch (const std::system_error &exception)
	{
		EXPECT_EQ(exception.code().value(), ERROR_CLASS_ALREADY_EXISTS);
		EXPECT_TRUE(contains(exception.what(), "RegisterClassExW"));
	}
}
#endif

TEST(WindowClassTest, MultipleIndependentClassesCanCoexist)
{
	spk::Platform::Window::Class first(uniqueIdentifier("Sparkle_ClassA_"));
	spk::Platform::Window::Class second(uniqueIdentifier("Sparkle_ClassB_"));
	spk::Platform::Window firstWindow;
	spk::Platform::Window secondWindow;

	EXPECT_NO_THROW(firstWindow.create(first, hiddenWindowInfo()));
	EXPECT_NO_THROW(secondWindow.create(second, hiddenWindowInfo()));
	EXPECT_NE(firstWindow.handle(), secondWindow.handle());

	firstWindow.destroy();
	secondWindow.destroy();
}
