#include <gtest/gtest.h>

#ifdef _WIN32
#	include <Windows.h>

#	include "platform/win32/message_queue.hpp"
#endif

#include <atomic>
#include <chrono>
#include <future>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

#include "platform/message_queue.hpp"
#include "platform/wake_event.hpp"
#include "platform/window.hpp"

namespace
{
	void ensureThreadQueueExists()
	{
#ifdef _WIN32
		MSG message{};
		::PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
#endif
	}

	std::string uniqueIdentifier(std::string_view prefix)
	{
		static std::atomic_uint64_t counter = 0;
		return std::string(prefix) + std::to_string(counter.fetch_add(1));
	}

#ifdef _WIN32
	bool contains(std::string_view text, std::string_view fragment)
	{
		return text.find(fragment) != std::string_view::npos;
	}
#endif
}

TEST(MessageQueueTest, StandardUsageWakesWithSuppliedEvent)
{
	spk::Platform::WakeEvent wake;
	std::promise<void> entered;
	std::promise<void> returned;
	std::thread waiter([&] {
		ensureThreadQueueExists();
		entered.set_value();
		spk::Platform::MessageQueue::waitForActivity(wake);
		returned.set_value();
	});

	entered.get_future().wait();
	wake.notify();
	EXPECT_EQ(returned.get_future().wait_for(std::chrono::seconds(5)), std::future_status::ready);
	waiter.join();
}

TEST(MessageQueueTest, DispatchPendingWithNoMessagesIsNoOp)
{
	ensureThreadQueueExists();
	EXPECT_NO_THROW(spk::Platform::MessageQueue::dispatchPending());
}

TEST(MessageQueueTest, RepeatedWakeupsCanDriveRepeatedWaits)
{
	spk::Platform::WakeEvent wake;
	std::promise<void> entered;
	std::promise<void> firstReturned;
	std::promise<void> secondReturned;
	std::promise<void> continueToSecond;
	std::shared_future<void> continueFuture = continueToSecond.get_future().share();

	std::thread waiter([&] {
		ensureThreadQueueExists();
		entered.set_value();
		spk::Platform::MessageQueue::waitForActivity(wake);
		firstReturned.set_value();
		continueFuture.wait();
		spk::Platform::MessageQueue::waitForActivity(wake);
		secondReturned.set_value();
	});

	entered.get_future().wait();
	wake.notify();
	EXPECT_EQ(firstReturned.get_future().wait_for(std::chrono::seconds(5)), std::future_status::ready);
	continueToSecond.set_value();
	wake.notify();
	EXPECT_EQ(secondReturned.get_future().wait_for(std::chrono::seconds(5)), std::future_status::ready);
	waiter.join();
}

#ifdef _WIN32
TEST(MessageQueueTest, DispatchPendingConsumesPostedQuitMessage)
{
	ensureThreadQueueExists();
	::PostQuitMessage(73);
	spk::Platform::MessageQueue::dispatchPending();

	MSG message{};
	EXPECT_FALSE(::PeekMessageW(&message, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE));
}

TEST(MessageQueueTest, DispatchPendingDispatchesPostedWindowMessage)
{
	spk::Platform::Window::Class windowClass(uniqueIdentifier("Sparkle_MessageQueue_"));
	spk::Platform::Window window;

	spk::Platform::Window::CreationInfo creation;
	creation.title = "MessageQueueTest";
	creation.width = 160;
	creation.height = 90;
	creation.visible = false;

	window.create(windowClass, creation);
	ASSERT_TRUE(::PostMessageW(reinterpret_cast<HWND>(window.handle()), WM_CLOSE, 0, 0));
	spk::Platform::MessageQueue::dispatchPending();
	EXPECT_TRUE(window.consumeClosureRequest());
	window.destroy();
}

TEST(MessageQueueTest, PostedMessagesRemainThreadAffine)
{
	constexpr UINT TestMessage = WM_APP + 71;
	std::promise<DWORD> threadIdPromise;
	std::promise<void> inspectPromise;
	std::shared_future<void> inspectFuture = inspectPromise.get_future().share();
	std::promise<bool> foundPromise;

	std::thread worker([&] {
		ensureThreadQueueExists();
		threadIdPromise.set_value(::GetCurrentThreadId());
		inspectFuture.wait();
		MSG message{};
		const BOOL found = ::PeekMessageW(&message, nullptr, TestMessage, TestMessage, PM_REMOVE);
		foundPromise.set_value(found != FALSE && message.message == TestMessage);
	});

	const DWORD workerId = threadIdPromise.get_future().get();
	ASSERT_TRUE(::PostThreadMessageW(workerId, TestMessage, 123, 456));
	spk::Platform::MessageQueue::dispatchPending();
	inspectPromise.set_value();
	EXPECT_TRUE(foundPromise.get_future().get());
	worker.join();
}

TEST(MessageQueueTest, MessageActivityWakesTheOwningThread)
{
	constexpr UINT TestMessage = WM_APP + 72;
	spk::Platform::WakeEvent wake;
	std::promise<DWORD> threadIdPromise;
	std::promise<UINT> messagePromise;

	std::thread worker([&] {
		ensureThreadQueueExists();
		threadIdPromise.set_value(::GetCurrentThreadId());
		spk::Platform::MessageQueue::waitForActivity(wake);
		MSG message{};
		const BOOL found = ::PeekMessageW(&message, nullptr, TestMessage, TestMessage, PM_REMOVE);
		messagePromise.set_value(found ? message.message : 0u);
	});

	const DWORD workerId = threadIdPromise.get_future().get();
	ASSERT_TRUE(::PostThreadMessageW(workerId, TestMessage, 0, 0));
	EXPECT_EQ(messagePromise.get_future().get(), TestMessage);
	worker.join();
}

TEST(MessageQueueTest, InvalidWaitHandleThrowsSystemError)
{
	try
	{
		spk::WinAPI::MessageQueue::waitForActivity(INVALID_HANDLE_VALUE);
		FAIL() << "Expected std::system_error";
	} catch (const std::system_error &exception)
	{
		EXPECT_EQ(exception.code().value(), ERROR_INVALID_HANDLE);
		EXPECT_TRUE(contains(exception.what(), "MsgWaitForMultipleObjectsEx"));
	}
}
#endif
