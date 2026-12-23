#pragma once

#include "platform/wake_event.hpp"

namespace spk::Platform
{
	class MessageQueue final
	{
	public:
		static void dispatchPending() noexcept;
		static void waitForActivity(const WakeEvent &wakeEvent);
	};
}
