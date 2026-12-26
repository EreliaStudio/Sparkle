#include "kernel/event/message_queue.hpp"

#include <poll.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <system_error>

#include "kernel/window/x11/window_internal.hpp"

namespace spk::Kernel
{
	namespace
	{
		void drainDescriptor(int descriptor) noexcept
		{
			std::uint64_t value = 0;
			while (true)
			{
				const ssize_t result = ::read(descriptor, &value, sizeof(value));
				if (result >= 0)
				{
					return;
				}
				if (errno == EINTR)
				{
					continue;
				}
				return;
			}
		}
	}

	void MessageQueue::dispatchPending() noexcept
	{
		Platform::dispatchPendingEvents();
	}

	void MessageQueue::waitForActivity(const WakeEvent &wakeEvent)
	{
		const int wakeDescriptor = static_cast<int>(wakeEvent.handle());
		while (true)
		{
			if (Platform::hasPendingEvents())
			{
				return;
			}

			pollfd descriptors[2]{};
			nfds_t count = 0;
			const int displayDescriptor = Platform::connectionFd();
			if (displayDescriptor >= 0)
			{
				descriptors[count++] = pollfd{.fd = displayDescriptor, .events = POLLIN, .revents = 0};
			}
			descriptors[count++] = pollfd{.fd = wakeDescriptor, .events = POLLIN, .revents = 0};

			const int ready = ::poll(descriptors, count, -1);
			if (ready < 0)
			{
				if (errno == EINTR)
				{
					continue;
				}
				throw std::system_error(errno, std::generic_category(), "poll");
			}

			for (nfds_t index = 0; index < count; ++index)
			{
				const short events = descriptors[index].revents;
				if ((events & (POLLERR | POLLHUP | POLLNVAL)) != 0)
				{
					throw std::system_error(EIO, std::generic_category(), "poll event queue");
				}
				if ((events & POLLIN) == 0)
				{
					continue;
				}
				if (descriptors[index].fd == wakeDescriptor)
				{
					drainDescriptor(wakeDescriptor);
					return;
				}
				return;
			}
		}
	}
}
