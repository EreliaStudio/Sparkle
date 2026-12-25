#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>

#include "application/event/record.hpp"
#include "application/window.hpp"
#include "core/container/thread_safe_fifo.hpp"
#include "gpu/rendering/window_surface.hpp"

static_assert(std::is_copy_constructible_v<spk::Window>);
static_assert(std::is_same_v<decltype(spk::BaseEventRecord::windowIdentifier), spk::Window::Identifier>);

namespace
{
	struct Parts
	{
		std::shared_ptr<spk::Window::Native> native = std::make_shared<spk::Window::Native>("window-native");
		std::shared_ptr<spk::Window::State> state = std::make_shared<spk::Window::State>("window-state");
		std::shared_ptr<spk::WindowSurface> surface = std::make_shared<spk::WindowSurface>("window-surface");
	};

	[[nodiscard]] spk::Rect2D testGeometry()
	{
		return spk::Rect2D{
			.anchor = {21, 34},
			.size = {640, 360}};
	}
}

TEST(WindowTest, StandardFacadeExposesRootGeometryClosingAndClosedState)
{
	Parts parts;
	parts.surface->setGeometry(testGeometry());
	spk::Window window(parts.native, parts.state, parts.surface);

	EXPECT_EQ(&window.root(), &parts.state->root());
	EXPECT_EQ(window.geometry(), parts.surface->geometry());
	EXPECT_FALSE(window.isClosing());
	EXPECT_FALSE(window.isClosed());

	parts.native->markReady();
	parts.state->markReady();
	EXPECT_FALSE(window.isClosing());

	parts.native->beginRelease();
	EXPECT_TRUE(window.isClosing());
	EXPECT_FALSE(window.isClosed());

	parts.native->markReleased();
	parts.state->markReleased();
	parts.surface->destroy();

	EXPECT_TRUE(window.isClosed());
	EXPECT_FALSE(window.isClosing());
}

TEST(WindowTest, AnyPartStartingReleaseMakesTheFacadeClosing)
{
	for (int releasingPart = 0; releasingPart < 3; ++releasingPart)
	{
		Parts parts;
		spk::Window window(parts.native, parts.state, parts.surface);

		if (releasingPart == 0)
		{
			parts.native->beginRelease();
		}
		else if (releasingPart == 1)
		{
			parts.state->beginRelease();
		}
		else
		{
			parts.surface->destroy();
		}

		EXPECT_TRUE(window.isClosing());
		EXPECT_FALSE(window.isClosed());
	}
}

TEST(WindowTest, ClosedRequiresEveryPartToBeReleased)
{
	Parts parts;
	spk::Window window(parts.native, parts.state, parts.surface);

	parts.native->markReleased();
	EXPECT_FALSE(window.isClosed());
	parts.state->markReleased();
	EXPECT_FALSE(window.isClosed());
	parts.surface->destroy();
	EXPECT_TRUE(window.isClosed());
}

TEST(WindowTest, ConstAndMutableRootAccessReferToTheSameObject)
{
	Parts parts;
	spk::Window window(parts.native, parts.state, parts.surface);
	const spk::Window &constWindow = window;

	EXPECT_EQ(&window.root(), &constWindow.root());
}

TEST(WindowTest, SharedPartsOutliveTheFacade)
{
	Parts parts;
	const auto native = parts.native;
	const auto state = parts.state;
	const auto surface = parts.surface;

	{
		spk::Window window(parts.native, parts.state, parts.surface);
		EXPECT_EQ(&window.root(), &state->root());
	}

	EXPECT_EQ(native->lifeCycle(), spk::WindowLifeCycle::Pending);
	EXPECT_EQ(state->lifeCycle(), spk::WindowLifeCycle::Pending);
	EXPECT_EQ(surface->lifeCycle(), spk::WindowLifeCycle::Pending);
	EXPECT_NO_THROW(surface->destroy());
}

TEST(WindowTest, InsertEventRecordStampsIdentifierAndForwardsToSink)
{
	Parts parts;
	std::optional<spk::EventRecord> inserted;
	spk::Window window(
		parts.native,
		parts.state,
		parts.surface,
		[&inserted](spk::EventRecord record) {
			inserted = std::move(record);
		});

	spk::KeyPressedRecord pressed{};
	pressed.key = spk::Keyboard::F24;
	pressed.windowIdentifier = "other-window";
	window.insertEventRecord(pressed);

	ASSERT_TRUE(inserted.has_value());
	const auto &forwarded = std::get<spk::KeyPressedRecord>(*inserted);
	EXPECT_EQ(forwarded.windowIdentifier, "window-state");
	EXPECT_EQ(forwarded.key, spk::Keyboard::F24);
	EXPECT_EQ(pressed.windowIdentifier, "other-window");
}

TEST(WindowTest, InsertsOrderedRecordsWithoutWaitingForAConsumer)
{
	Parts parts;
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	spk::Window window(parts.native, parts.state, parts.surface, events.producer);

	spk::KeyPressedRecord pressed{};
	pressed.windowIdentifier = "another-window";
	pressed.key = spk::Keyboard::F24;
	window.insertEventRecord(pressed);
	spk::MouseMovedRecord moved{};
	moved.windowIdentifier = "another-window";
	moved.position = {17, 29};
	window.insertEventRecord(moved);
	spk::TextInputRecord text{};
	text.windowIdentifier = "another-window";
	text.glyph = U'\u00e9';
	window.insertEventRecord(text);
	spk::KeyReleasedRecord released{};
	released.windowIdentifier = "another-window";
	released.key = spk::Keyboard::F24;
	window.insertEventRecord(released);

	const auto &records = events.consumer.drain();
	ASSERT_EQ(records.size(), 4u);
	ASSERT_TRUE(std::holds_alternative<spk::KeyPressedRecord>(records[0]));
	ASSERT_TRUE(std::holds_alternative<spk::MouseMovedRecord>(records[1]));
	ASSERT_TRUE(std::holds_alternative<spk::TextInputRecord>(records[2]));
	ASSERT_TRUE(std::holds_alternative<spk::KeyReleasedRecord>(records[3]));
	EXPECT_EQ(std::get<spk::KeyPressedRecord>(records[0]).key, spk::Keyboard::F24);
	EXPECT_EQ(std::get<spk::MouseMovedRecord>(records[1]).position, spk::Vector2Int(17, 29));
	EXPECT_EQ(std::get<spk::TextInputRecord>(records[2]).glyph, U'\u00e9');
	EXPECT_EQ(std::get<spk::KeyReleasedRecord>(records[3]).key, spk::Keyboard::F24);
	for (const auto &record : records)
	{
		std::visit([](const auto &value) {
			EXPECT_EQ(value.windowIdentifier, "window-state");
		},
				   record);
	}
	EXPECT_EQ(pressed.windowIdentifier, "another-window");
}

TEST(WindowTest, ConcurrentFacadeCopiesPublishToTheSameQueueInProducerOrder)
{
	Parts parts;
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	spk::Window window(parts.native, parts.state, parts.surface, events.producer);
	const auto publish = [window](int source) mutable {
		for (int sequence = 0; sequence < 64; ++sequence)
		{
			spk::MouseMovedRecord record{};
			record.position = {source, sequence};
			window.insertEventRecord(record);
		}
	};
	std::jthread first(publish, 0);
	std::jthread second(publish, 1);
	first.join();
	second.join();

	const auto &records = events.consumer.drain();
	ASSERT_EQ(records.size(), 128u);
	std::array<int, 2> nextSequence{};
	for (const auto &record : records)
	{
		ASSERT_TRUE(std::holds_alternative<spk::MouseMovedRecord>(record));
		const auto &moved = std::get<spk::MouseMovedRecord>(record);
		ASSERT_GE(moved.position.x, 0);
		ASSERT_LT(moved.position.x, 2);
		EXPECT_EQ(moved.position.y, nextSequence[moved.position.x]++);
		EXPECT_EQ(moved.windowIdentifier, "window-state");
	}
	EXPECT_EQ(nextSequence, (std::array<int, 2>{64, 64}));
}

TEST(WindowTest, RejectsInsertionWithoutAProducer)
{
	Parts parts;
	spk::Window window(parts.native, parts.state, parts.surface);

	EXPECT_THROW(window.insertEventRecord(spk::KeyPressedRecord{}), std::logic_error);
}

TEST(WindowTest, RejectsEmptySinkWithoutPublishing)
{
	Parts parts;
	spk::Window window(parts.native, parts.state, parts.surface, spk::Window::EventRecordSink{});

	EXPECT_THROW(window.insertEventRecord(spk::KeyPressedRecord{}), std::logic_error);
}

TEST(WindowTest, RejectsInsertionAfterClosureStartsWithoutRevokingQueuedRecords)
{
	for (int releasingPart = 0; releasingPart < 3; ++releasingPart)
	{
		Parts parts;
		auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
		spk::Window window(parts.native, parts.state, parts.surface, events.producer);
		window.insertEventRecord(spk::KeyPressedRecord{});
		if (releasingPart == 0)
		{
			parts.native->beginRelease();
		}
		else if (releasingPart == 1)
		{
			parts.state->beginRelease();
		}
		else
		{
			parts.surface->destroy();
		}

		EXPECT_TRUE(window.isClosing());
		EXPECT_THROW(window.insertEventRecord(spk::KeyReleasedRecord{}), std::logic_error);
		const auto &records = events.consumer.drain();
		ASSERT_EQ(records.size(), 1u);
		EXPECT_TRUE(std::holds_alternative<spk::KeyPressedRecord>(records.front()));
	}
}

TEST(WindowTest, CopiedFacadeRejectsInsertionAfterOriginalFacadeAndWindowClose)
{
	Parts parts;
	auto events = spk::ThreadSafeFIFO<spk::EventRecord>::create();
	std::optional<spk::Window> copy;
	{
		spk::Window original(parts.native, parts.state, parts.surface, events.producer);
		copy.emplace(original);
	}
	parts.native->markReleased();
	parts.state->markReleased();
	parts.surface->destroy();

	ASSERT_TRUE(copy->isClosed());
	EXPECT_THROW(copy->insertEventRecord(spk::KeyPressedRecord{}), std::logic_error);
	EXPECT_TRUE(events.consumer.drain().empty());
}
