#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>
#include <type_traits>

#include "kernel/event/message_queue.hpp"
#include "kernel/event/wake_event.hpp"

static_assert(!std::is_copy_constructible_v<spk::Kernel::WakeEvent>);
static_assert(!std::is_move_constructible_v<spk::Kernel::WakeEvent>);
static_assert(!std::is_copy_assignable_v<spk::Kernel::WakeEvent>);
static_assert(!std::is_move_assignable_v<spk::Kernel::WakeEvent>);

TEST(WakeEventTest, StandardUsage)
{
	spk::Kernel::WakeEvent event;
	ASSERT_NE(event.handle(), 0u);
	std::atomic_bool returned = false;
	std::thread waiter([&] {
		spk::Kernel::MessageQueue::waitForActivity(event);
		returned.store(true);
	});
	std::this_thread::sleep_for(std::chrono::milliseconds(20));
	event.notify();
	waiter.join();
	EXPECT_TRUE(returned.load());
}

TEST(WakeEventTest, DispatchPendingWithNoEventsIsNoOp)
{
	EXPECT_NO_THROW(spk::Kernel::MessageQueue::dispatchPending());
}

TEST(WakeEventTest, RepeatedWakeupsDriveRepeatedWaits)
{
	spk::Kernel::WakeEvent event;
	for (int iteration = 0; iteration < 3; ++iteration)
	{
		std::atomic_bool returned = false;
		std::thread waiter([&] {
			spk::Kernel::MessageQueue::waitForActivity(event);
			returned.store(true);
		});
		event.notify();
		waiter.join();
		EXPECT_TRUE(returned.load());
	}
}
