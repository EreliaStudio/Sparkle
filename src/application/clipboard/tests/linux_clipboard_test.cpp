#include <gtest/gtest.h>

#include <cstdlib>
#include <optional>

#include "application/clipboard.hpp"

namespace
{
	bool hasDisplay()
	{
		return std::getenv("DISPLAY") != nullptr;
	}
}

TEST(ClipboardTest, UnicodeRoundTrip)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	const spk::Clipboard::Text text = U"Sparkle - café - 日本語 - 😀";
	ASSERT_TRUE(spk::Clipboard::writeText(text));
	EXPECT_TRUE(spk::Clipboard::hasText());
	const auto result = spk::Clipboard::readText();
	ASSERT_TRUE(result.has_value());
	EXPECT_EQ(*result, text);
}

TEST(ClipboardTest, EmptyTextRoundTrips)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	const spk::Clipboard::Text text;
	ASSERT_TRUE(spk::Clipboard::writeText(text));
	const auto result = spk::Clipboard::readText();
	ASSERT_TRUE(result.has_value());
	EXPECT_EQ(*result, text);
}

TEST(ClipboardTest, WriteReplacesExistingText)
{
	if (!hasDisplay())
	{
		GTEST_SKIP() << "X11 display is not available";
		return;
	}
	ASSERT_TRUE(spk::Clipboard::writeText(U"before"));
	ASSERT_TRUE(spk::Clipboard::writeText(U"after"));
	EXPECT_EQ(spk::Clipboard::readText(), std::optional<spk::Clipboard::Text>(U"after"));
}
