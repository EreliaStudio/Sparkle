#include "input/macro.hpp"

#include <gtest/gtest.h>

#include <type_traits>
#include <utility>

static_assert(!std::is_default_constructible_v<spk::Macro>);
static_assert(!std::is_constructible_v<spk::Macro, spk::Macro::InputContainer>);
static_assert(std::is_nothrow_copy_constructible_v<spk::Macro>);
static_assert(std::is_nothrow_copy_assignable_v<spk::Macro>);
static_assert(std::is_nothrow_move_constructible_v<spk::Macro>);

TEST(MacroTest, BuildsEmptyMacro)
{
	spk::Macro::Builder builder;
	EXPECT_NO_THROW(static_cast<void>(builder.build()));
}

TEST(MacroTest, SupportsCopyAndBuilderReuse)
{
	spk::Macro::Builder builder;
	builder.add("/keyPress Z");
	builder.add("/wait 2000");
	builder.add("/keyRelease Z");
	const auto first = builder.build();

	auto copy = first;
	builder.add("/mouseMove 10 20");
	const auto second = builder.build();
	EXPECT_NO_THROW(copy = second);
	EXPECT_NO_THROW(static_cast<void>(spk::Macro(std::move(copy))));
}
