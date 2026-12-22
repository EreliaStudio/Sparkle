#include <gtest/gtest.h>

#include <Windows.h>

#include <future>
#include <thread>
#include <type_traits>

#include "kernel/event/wake_event.hpp"

static_assert(!std::is_copy_constructible_v<spk::Kernel::WakeEvent>);
static_assert(!std::is_move_constructible_v<spk::Kernel::WakeEvent>);
static_assert(!std::is_copy_assignable_v<spk::Kernel::WakeEvent>);
static_assert(!std::is_move_assignable_v<spk::Kernel::WakeEvent>);

TEST(WakeEventTest, StandardUsage)
{
	spk::Kernel::WakeEvent event;
	ASSERT_NE(event.handle(), 0u);

	std::promise<DWORD> resultPromise;
	std::thread waiter([&] {
		resultPromise.set_value(::WaitForSingleObject(
			reinterpret_cast<HANDLE>(event.handle()),
			5000));
	});

	event.notify();
	EXPECT_EQ(resultPromise.get_future().get(), WAIT_OBJECT_0);
	waiter.join();

	EXPECT_EQ(
		::WaitForSingleObject(reinterpret_cast<HANDLE>(event.handle()), 0),
		WAIT_TIMEOUT);
}

TEST(WakeEventTest, AutoResetRequiresAnotherNotification)
{
	spk::Kernel::WakeEvent event;
	HANDLE handle = reinterpret_cast<HANDLE>(event.handle());
	event.notify();
	EXPECT_EQ(::WaitForSingleObject(handle, 1000), WAIT_OBJECT_0);
	EXPECT_EQ(::WaitForSingleObject(handle, 0), WAIT_TIMEOUT);

	event.notify();
	EXPECT_EQ(::WaitForSingleObject(handle, 1000), WAIT_OBJECT_0);
	EXPECT_EQ(::WaitForSingleObject(handle, 0), WAIT_TIMEOUT);
}
