#include "kernel/event/message_queue.hpp"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <system_error>

namespace spk::Kernel
{
	void MessageQueue::dispatchPending() noexcept
	{
		MSG message{};
		while (::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE)
		{
			::TranslateMessage(&message);
			::DispatchMessageW(&message);
		}
	}

	void MessageQueue::waitForActivity(const WakeEvent &wakeEvent)
	{
		HANDLE handle = reinterpret_cast<HANDLE>(wakeEvent.handle());
		const DWORD result = ::MsgWaitForMultipleObjectsEx(
			1,
			&handle,
			INFINITE,
			QS_ALLINPUT,
			MWMO_INPUTAVAILABLE);

		if (result == WAIT_FAILED)
		{
			throw std::system_error(static_cast<int>(::GetLastError()), std::system_category(), "MsgWaitForMultipleObjectsEx");
		}
	}
}
