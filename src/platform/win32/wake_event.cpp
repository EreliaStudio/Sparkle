#include "platform/wake_event.hpp"

#include <cstdint>
#include <memory>

#include "platform/win32/wake_event.hpp"

namespace spk::Platform
{
	struct WakeEvent::Impl
	{
		WinAPI::WakeEvent event;
	};

	WakeEvent::WakeEvent() : _impl(std::make_unique<Impl>())
	{
	}

	WakeEvent::~WakeEvent() = default;

	void WakeEvent::notify() const
	{
		_impl->event.notify();
	}

	std::uintptr_t WakeEvent::handle() const noexcept
	{
		return reinterpret_cast<std::uintptr_t>(_impl->event.handle());
	}
}
