#include <gtest/gtest.h>

#include <Windows.h>

#include <chrono>
#include <future>
#include <system_error>
#include <thread>

#include "kernel/event/message_queue.hpp"
#include "kernel/event/wake_event.hpp"

namespace
{
	void ensureThreadQueueExists()
	{
		MSG message{};
		::PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
	}
}

TEST(MessageQueueTest, StandardUsageWakesWithSuppliedEvent)
{
	spk::Kernel::WakeEvent wake;
	std::promise<void> entered;
	std::promise<void> returned;
	std::thread waiter([&] {
		ensureThreadQueueExists();
		entered.set_value();
		spk::Kernel::MessageQueue::waitForActivity(wake);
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
	EXPECT_NO_THROW(spk::Kernel::MessageQueue::dispatchPending());
}

TEST(MessageQueueTest, DispatchPendingConsumesPostedQuitMessage)
{
	ensureThreadQueueExists();
	::PostQuitMessage(73);
	spk::Kernel::MessageQueue::dispatchPending();

	MSG message{};
	EXPECT_FALSE(::PeekMessageW(&message, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE));
}

TEST(MessageQueueTest, RepeatedWakeupsCanDriveRepeatedWaits)
{
	spk::Kernel::WakeEvent wake;
	std::promise<void> entered;
	std::promise<void> firstReturned;
	std::promise<void> secondReturned;
	std::promise<void> continueToSecond;
	std::shared_future<void> continueFuture = continueToSecond.get_future().share();

	std::thread waiter([&] {
		ensureThreadQueueExists();
		entered.set_value();
		spk::Kernel::MessageQueue::waitForActivity(wake);
		firstReturned.set_value();
		continueFuture.wait();
		spk::Kernel::MessageQueue::waitForActivity(wake);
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
	spk::Kernel::MessageQueue::dispatchPending();
	inspectPromise.set_value();
	EXPECT_TRUE(foundPromise.get_future().get());
	worker.join();
}

TEST(MessageQueueTest, MessageActivityWakesTheOwningThread)
{
	constexpr UINT TestMessage = WM_APP + 72;
	spk::Kernel::WakeEvent wake;
	std::promise<DWORD> threadIdPromise;
	std::promise<UINT> messagePromise;

	std::thread worker([&] {
		ensureThreadQueueExists();
		threadIdPromise.set_value(::GetCurrentThreadId());
		spk::Kernel::MessageQueue::waitForActivity(wake);
		MSG message{};
		const BOOL found = ::PeekMessageW(&message, nullptr, TestMessage, TestMessage, PM_REMOVE);
		messagePromise.set_value(found ? message.message : 0u);
	});

	const DWORD workerId = threadIdPromise.get_future().get();
	ASSERT_TRUE(::PostThreadMessageW(workerId, TestMessage, 0, 0));
	EXPECT_EQ(messagePromise.get_future().get(), TestMessage);
	worker.join();
}
