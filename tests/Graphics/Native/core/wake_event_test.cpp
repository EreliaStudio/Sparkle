#include <gtest/gtest.h>

#ifdef _WIN32
#	include <Windows.h>

#	include "platform/win32/wake_event.hpp"
#endif

#include <chrono>
#include <cstdint>
#include <future>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <type_traits>

#include "platform/message_queue.hpp"
#include "platform/wake_event.hpp"

namespace
{
	void ensureThreadQueueExists()
	{
#ifdef _WIN32
		MSG message{};
		::PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
#endif
	}

#ifdef _WIN32
	BOOL WINAPI failSetEvent(HANDLE)
	{
		::SetLastError(ERROR_INVALID_HANDLE);
		return FALSE;
	}

	HANDLE WINAPI failCreateEvent(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCWSTR)
	{
		::SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return nullptr;
	}

	bool contains(std::string_view text, std::string_view fragment)
	{
		return text.find(fragment) != std::string_view::npos;
	}
#endif
}

static_assert(!std::is_copy_constructible_v<spk::Platform::WakeEvent>);
static_assert(!std::is_move_constructible_v<spk::Platform::WakeEvent>);
static_assert(!std::is_copy_assignable_v<spk::Platform::WakeEvent>);
static_assert(!std::is_move_assignable_v<spk::Platform::WakeEvent>);

TEST(WakeEventTest, StandardUsage)
{
	spk::Platform::WakeEvent event;
	ASSERT_NE(event.handle(), 0u);
#ifdef _WIN32
	EXPECT_NE(event.handle(), reinterpret_cast<std::uintptr_t>(INVALID_HANDLE_VALUE));
#endif

	std::promise<void> entered;
	std::promise<void> returned;
	std::thread waiter([&] {
		ensureThreadQueueExists();
		entered.set_value();
		spk::Platform::MessageQueue::waitForActivity(event);
		returned.set_value();
	});

	entered.get_future().wait();
	event.notify();
	EXPECT_EQ(returned.get_future().wait_for(std::chrono::seconds(5)), std::future_status::ready);
	waiter.join();
}

TEST(WakeEventTest, AutoResetRequiresAnotherNotification)
{
	spk::Platform::WakeEvent event;
	ensureThreadQueueExists();
	event.notify();
	spk::Platform::MessageQueue::waitForActivity(event);

	std::promise<void> entered;
	std::promise<void> returned;
	std::future<void> returnedFuture = returned.get_future();
	std::thread waiter([&] {
		ensureThreadQueueExists();
		entered.set_value();
		spk::Platform::MessageQueue::waitForActivity(event);
		returned.set_value();
	});

	entered.get_future().wait();
	EXPECT_EQ(returnedFuture.wait_for(std::chrono::milliseconds(100)), std::future_status::timeout);
	event.notify();
	EXPECT_EQ(returnedFuture.wait_for(std::chrono::seconds(5)), std::future_status::ready);
	waiter.join();
}

#ifdef _WIN32
TEST(WakeEventTest, SetEventFailureReportsCodeAndOperation)
{
	spk::WinAPI::WakeEvent event(&failSetEvent);

	try
	{
		event.notify();
		FAIL() << "Expected std::system_error";
	} catch (const std::system_error &exception)
	{
		EXPECT_EQ(exception.code().value(), ERROR_INVALID_HANDLE);
		EXPECT_TRUE(contains(exception.what(), "SetEvent"));
	}
}

TEST(WakeEventTest, CreateEventFailureReportsCodeAndOperation)
{
	try
	{
		spk::WinAPI::WakeEvent event(::SetEvent, &failCreateEvent);
		FAIL() << "Expected std::system_error";
	} catch (const std::system_error &exception)
	{
		EXPECT_EQ(exception.code().value(), ERROR_NOT_ENOUGH_MEMORY);
		EXPECT_TRUE(contains(exception.what(), "CreateEventW"));
	}
}
#endif
