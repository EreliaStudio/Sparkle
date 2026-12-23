#include "kernel/event/wake_event.hpp"

#include <sys/eventfd.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <system_error>

namespace spk::Kernel
{
	struct WakeEvent::Impl
	{
		int descriptor = -1;

		Impl()
		{
			descriptor = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
			if (descriptor < 0)
			{
				throw std::system_error(errno, std::generic_category(), "eventfd");
			}
		}

		~Impl()
		{
			if (descriptor >= 0)
			{
				::close(descriptor);
			}
		}
	};

	WakeEvent::WakeEvent() :
		_impl(std::make_unique<Impl>())
	{
	}

	WakeEvent::~WakeEvent() = default;

	void WakeEvent::notify() const
	{
		constexpr std::uint64_t value = 1;
		ssize_t written = 0;
		do
		{
			written = ::write(_impl->descriptor, &value, sizeof(value));
		} while (written < 0 && errno == EINTR);
		if (written < 0 && errno != EAGAIN)
		{
			throw std::system_error(errno, std::generic_category(), "write(eventfd)");
		}
	}

	std::uintptr_t WakeEvent::handle() const noexcept
	{
		return static_cast<std::uintptr_t>(_impl->descriptor);
	}
}
