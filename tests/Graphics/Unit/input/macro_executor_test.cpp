#include "input/macro.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

static_assert(!std::is_copy_constructible_v<spk::Macro::Executor>);
static_assert(!std::is_move_constructible_v<spk::Macro::Executor>);
static_assert(!std::is_copy_assignable_v<spk::Macro::Executor>);
static_assert(!std::is_move_assignable_v<spk::Macro::Executor>);

namespace
{
	[[nodiscard]] spk::Macro macro(std::initializer_list<std::string> commands)
	{
		spk::Macro::Builder builder;
		for (const auto &command : commands)
		{
			builder.add(command);
		}
		return builder.build();
	}

	[[nodiscard]] spk::Window target(spk::ThreadSafeFIFO<spk::EventRecord>::Producer producer, const std::string &identifier = "target")
	{
		return spk::Window(identifier, std::make_shared<spk::Window::Native>(identifier), std::make_shared<spk::Window::State>(identifier), std::make_shared<spk::Window::Surface>(identifier), std::move(producer));
	}
}

TEST(MacroExecutorTest, EnqueuesOrderedKeyboardMouseAndUnicodeRecordsWithoutConsumption)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto window = target(events.producer);
	spk::Macro::Executor executor;
	executor.execute(macro({"/mouseMove -3 20", "/mousePress Left", "/keyPress Z", "/textInput U+0020", "/textInput U+1F600", "/mouseScroll 0 -1.5", "/keyRelease Z", "/mouseRelease Left", "/mouseDoubleClick Right"}), window);

	const auto &records = events.consumer.drain();
	ASSERT_EQ(records.size(), 9u);
	EXPECT_EQ(std::get<spk::MouseMovedRecord>(records[0]).position, spk::Vector2Int(-3, 20));
	EXPECT_EQ(std::get<spk::MouseButtonPressedRecord>(records[1]).button, spk::Mouse::Left);
	EXPECT_EQ(std::get<spk::KeyPressedRecord>(records[2]).key, spk::Keyboard::Z);
	EXPECT_EQ(std::get<spk::TextInputRecord>(records[3]).glyph, U' ');
	EXPECT_EQ(std::get<spk::TextInputRecord>(records[4]).glyph, U'\U0001F600');
	EXPECT_EQ(std::get<spk::MouseWheelScrolledRecord>(records[5]).value, spk::Vector2(0, -1.5f));
	EXPECT_EQ(std::get<spk::KeyReleasedRecord>(records[6]).key, spk::Keyboard::Z);
	EXPECT_EQ(std::get<spk::MouseButtonReleasedRecord>(records[7]).button, spk::Mouse::Left);
	EXPECT_EQ(std::get<spk::MouseButtonDoubleClickedRecord>(records[8]).button, spk::Mouse::Right);
	for (const auto &record : records)
	{
		std::visit([](const auto &value) {
			EXPECT_EQ(value.windowIdentifier, "target");
		},
				   record);
	}
}

TEST(MacroExecutorTest, CopiedMacrosRetainIndependentSequencesAcrossBuilderReuse)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto window = target(events.producer);
	spk::Macro::Executor executor;
	spk::Macro::Builder builder;
	builder.add("/keyPress A");
	const auto first = builder.build();
	const auto copy = first;
	builder.add("/keyPress B");
	const auto second = builder.build();

	executor.execute(copy, window);
	executor.execute(second, window);
	executor.execute(first, window);
	const auto &records = events.consumer.drain();
	ASSERT_EQ(records.size(), 3u);
	EXPECT_EQ(std::get<spk::KeyPressedRecord>(records[0]).key, spk::Keyboard::A);
	EXPECT_EQ(std::get<spk::KeyPressedRecord>(records[1]).key, spk::Keyboard::B);
	EXPECT_EQ(std::get<spk::KeyPressedRecord>(records[2]).key, spk::Keyboard::A);
}

TEST(MacroExecutorTest, ReusesExecutorForAnotherTargetAndClearsItsBinding)
{
	auto firstEvents = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto secondEvents = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto first = target(firstEvents.producer, "first");
	auto second = target(secondEvents.producer, "second");
	spk::Macro::Executor executor;
	const auto input = macro({"/keyPress Z"});
	executor.execute(input, first);
	executor.execute(input, second);
	ASSERT_EQ(firstEvents.consumer.drain().size(), 1u);
	const auto &records = secondEvents.consumer.drain();
	ASSERT_EQ(records.size(), 1u);
	EXPECT_EQ(std::get<spk::KeyPressedRecord>(records.front()).windowIdentifier, "second");
	EXPECT_THROW(static_cast<void>(executor.commandParser().execute("/keyPress Z")), spk::Exception);
	const auto &constant = executor;
	EXPECT_EQ(&constant.commandParser(), &executor.commandParser());
}

TEST(MacroExecutorTest, WaitUsesRealElapsedTime)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto window = target(events.producer);
	spk::Macro::Executor executor;
	const auto begin = std::chrono::steady_clock::now();
	executor.execute(macro({"/wait 40", "/wait 0"}), window);
	EXPECT_GE(std::chrono::steady_clock::now() - begin, std::chrono::milliseconds(40));
	EXPECT_TRUE(events.consumer.drain().empty());
	EXPECT_THROW(static_cast<void>(executor.commandParser().execute("/wait 0")), spk::Exception);
}

TEST(MacroExecutorTest, InvalidCommandsStopWithContextAndExecutorRemainsReusable)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto window = target(events.producer);
	spk::Macro::Executor executor;
	int calls = 0;
	executor.commandParser().addCommand({
		.name = "mark",
		.description = "Record progress",
		.parameters = {},
		.callback = [&](const auto &) {
			++calls;
		},
	});
	for (const auto &invalid : {"/unknown", "/keyPress NotAKey", "/keyPress", "/keyRelease Z extra", "/mousePress Other", "/mouseMove 2x 4", "/mouseScroll nan 0", "/textInput U+D800", "/textInput U+110000", "/textInput U+", "/wait -1", "/wait 999999999999999999999999", "/wait 1x", "/keyPress Z --help", "/keyPress --unexpected Z"})
	{
		SCOPED_TRACE(invalid);
		calls = 0;
		try
		{
			executor.execute(macro({"/mark", invalid, "/mark"}), window);
			FAIL() << "Invalid macro command was accepted";
		} catch (const spk::Exception &error)
		{
			EXPECT_NE(std::string(error.what()).find("Macro command 2"), std::string::npos);
			EXPECT_NE(std::string(error.what()).find(invalid), std::string::npos);
		}
		EXPECT_EQ(calls, 1);
		EXPECT_TRUE(events.consumer.drain().empty());
		EXPECT_NO_THROW(executor.execute(macro({}), window));
	}
}

TEST(MacroExecutorTest, CustomCommandExceptionsRetainTheirCauseAndClearTheTarget)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto window = target(events.producer);
	spk::Macro::Executor executor;
	executor.commandParser().addCommand({
		.name = "fail",
		.description = "Inject failure",
		.parameters = {},
		.callback = [](const auto &) {
			throw std::runtime_error("callback failed");
		},
	});
	try
	{
		executor.execute(macro({"/fail", "/keyPress Z"}), window);
		FAIL() << "Custom exception was ignored";
	} catch (const spk::Exception &error)
	{
		EXPECT_NE(std::string(error.what()).find("callback failed"), std::string::npos);
		EXPECT_NE(error.cause(), nullptr);
	}
	EXPECT_TRUE(events.consumer.drain().empty());
	EXPECT_THROW(static_cast<void>(executor.commandParser().execute("/keyPress Z")), spk::Exception);
	EXPECT_NO_THROW(executor.execute(macro({}), window));
}

TEST(MacroExecutorTest, RejectsReentryWithoutDamagingLaterInvocations)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto window = target(events.producer);
	spk::Macro::Executor executor;
	const auto empty = macro({});
	executor.commandParser().addCommand({
		.name = "reenter",
		.description = "Attempt nested execution",
		.parameters = {},
		.callback = [&](const auto &) {
			executor.execute(empty, window);
		},
	});
	EXPECT_THROW(executor.execute(macro({"/reenter", "/keyPress Z"}), window), spk::Exception);
	EXPECT_TRUE(events.consumer.drain().empty());
	EXPECT_NO_THROW(executor.execute(empty, window));
}

TEST(MacroExecutorTest, KeepsTheInvocationSnapshotIfACustomCommandReplacesTheSourceHandle)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto window = target(events.producer);
	spk::Macro::Executor executor;
	auto input = macro({"/replace", "/keyPress A"});
	const auto replacement = macro({"/keyPress B"});
	executor.commandParser().addCommand({
		.name = "replace",
		.description = "Replace source handle",
		.parameters = {},
		.callback = [&](const auto &) {
			input = replacement;
		},
	});
	executor.execute(input, window);
	executor.execute(input, window);
	const auto &records = events.consumer.drain();
	ASSERT_EQ(records.size(), 2u);
	EXPECT_EQ(std::get<spk::KeyPressedRecord>(records[0]).key, spk::Keyboard::A);
	EXPECT_EQ(std::get<spk::KeyPressedRecord>(records[1]).key, spk::Keyboard::B);
}

TEST(MacroExecutorTest, RejectsMovedFromMacrosAndExecutesTheMovedResource)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto window = target(events.producer);
	spk::Macro::Executor executor;
	auto input = macro({"/keyPress Z"});
	const auto moved = std::move(input);
	EXPECT_THROW(executor.execute(input, window), spk::Exception);
	EXPECT_NO_THROW(executor.execute(moved, window));
	EXPECT_EQ(events.consumer.drain().size(), 1u);
}

TEST(MacroExecutorTest, StopsAfterACommandStartsClosingTheSharedTarget)
{
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	auto native = std::make_shared<spk::Window::Native>("closing");
	spk::Window window("closing", native, std::make_shared<spk::Window::State>("closing"), std::make_shared<spk::Window::Surface>("closing"), events.producer);
	spk::Macro::Executor executor;
	executor.commandParser().addCommand({
		.name = "close",
		.description = "Start closure",
		.parameters = {},
		.callback = [&](const auto &) {
			native->beginRelease();
		},
	});
	EXPECT_THROW(executor.execute(macro({"/close", "/keyPress Z"}), window), spk::Exception);
	EXPECT_TRUE(events.consumer.drain().empty());
	EXPECT_THROW(executor.execute(macro({}), window), spk::Exception);
}
