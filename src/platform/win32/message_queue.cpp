#include "platform/message_queue.hpp"

#include "platform/win32/message_queue.hpp"

namespace spk::Platform
{
	void MessageQueue::dispatchPending() noexcept
	{
		WinAPI::MessageQueue::dispatchPending();
	}

	void MessageQueue::waitForActivity(const WakeEvent &wakeEvent)
	{
		WinAPI::MessageQueue::waitForActivity(reinterpret_cast<HANDLE>(wakeEvent.handle()));
	}
}
