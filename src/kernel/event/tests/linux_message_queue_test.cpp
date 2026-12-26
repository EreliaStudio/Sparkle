#include <gtest/gtest.h>

#include <chrono>
#include <future>
#include <thread>

#include "kernel/event/message_queue.hpp"
#include "kernel/event/wake_event.hpp"

TEST(MessageQueueTest, StandardUsageWakesWithSuppliedEvent)
{
	spk::Kernel::WakeEvent wake;
	std::promise<void> returned;
	std::thread waiter([&] {
		spk::Kernel::MessageQueue::waitForActivity(wake);
		returned.set_value();
	});
	wake.notify();
	EXPECT_EQ(returned.get_future().wait_for(std::chrono::seconds(5)), std::future_status::ready);
	waiter.join();
}

TEST(MessageQueueTest, DispatchPendingWithNoMessagesIsNoOp)
{
	EXPECT_NO_THROW(spk::Kernel::MessageQueue::dispatchPending());
}
