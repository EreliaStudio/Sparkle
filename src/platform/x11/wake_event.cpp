#include "platform/wake_event.hpp"

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <system_error>

#include <sys/eventfd.h>
#include <unistd.h>

namespace spk::Platform
{
	struct WakeEvent::Impl
	{
		int descriptor = -1;
	};

	WakeEvent::WakeEvent() :
		_impl(std::make_unique<Impl>())
	{
		_impl->descriptor = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
		if (_impl->descriptor < 0)
		{
			throw std::system_error(errno, std::generic_category(), "eventfd");
		}
	}

	WakeEvent::~WakeEvent()
	{
		if (_impl->descriptor >= 0)
		{
			::close(_impl->descriptor);
		}
	}

	void WakeEvent::notify() const
	{
		const std::uint64_t value = 1;
		const ssize_t written = ::write(_impl->descriptor, &value, sizeof(value));
		if (written < 0 && errno != EAGAIN)
		{
			throw std::system_error(errno, std::generic_category(), "write eventfd");
		}
	}

	std::uintptr_t WakeEvent::handle() const noexcept
	{
		return static_cast<std::uintptr_t>(_impl->descriptor);
	}
}
