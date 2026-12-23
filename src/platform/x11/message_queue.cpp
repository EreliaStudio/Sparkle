#include "platform/message_queue.hpp"

#include <cerrno>
#include <cstdint>
#include <poll.h>
#include <system_error>
#include <unistd.h>

#include <X11/Xlib.h>

#include "x11_internal.hpp"

namespace spk::Platform
{
	void MessageQueue::dispatchPending() noexcept
	{
		try
		{
			X11Detail::dispatchEvents();
		} catch (...)
		{
		}
	}

	void MessageQueue::waitForActivity(const WakeEvent &wakeEvent)
	{
		const int wakeDescriptor = static_cast<int>(wakeEvent.handle());
		const int x11Descriptor = ConnectionNumber(X11Detail::display());

		while (true)
		{
			pollfd descriptors[2] = {
				{.fd = x11Descriptor, .events = POLLIN, .revents = 0},
				{.fd = wakeDescriptor, .events = POLLIN, .revents = 0}};
			const int result = ::poll(descriptors, 2, -1);
			if (result < 0)
			{
				if (errno == EINTR)
				{
					continue;
				}
				throw std::system_error(errno, std::generic_category(), "poll");
			}
			if ((descriptors[1].revents & POLLIN) != 0)
			{
				std::uint64_t value = 0;
				while (::read(wakeDescriptor, &value, sizeof(value)) < 0 && errno == EINTR)
				{
				}
			}
			if ((descriptors[0].revents & POLLIN) != 0 || (descriptors[1].revents & POLLIN) != 0)
			{
				return;
			}
		}
	}
}
