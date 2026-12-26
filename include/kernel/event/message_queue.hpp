#pragma once

#include "kernel/event/wake_event.hpp"

namespace spk::Kernel
{
	class MessageQueue final
	{
	public:
		static void dispatchPending() noexcept;
		static void waitForActivity(const WakeEvent &wakeEvent);
	};
}
