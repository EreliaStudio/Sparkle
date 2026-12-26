#include "kernel/event/wake_event.hpp"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <stdexcept>
#include <system_error>

namespace spk::Kernel
{
	struct WakeEvent::Impl
	{
		HANDLE handle = nullptr;

		Impl()
		{
			handle = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
			if (handle == nullptr)
			{
				throw std::system_error(static_cast<int>(::GetLastError()), std::system_category(), "CreateEventW");
			}
		}

		~Impl()
		{
			if (handle != nullptr)
			{
				::CloseHandle(handle);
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
		if (::SetEvent(_impl->handle) == FALSE)
		{
			throw std::system_error(static_cast<int>(::GetLastError()), std::system_category(), "SetEvent");
		}
	}

	std::uintptr_t WakeEvent::handle() const noexcept
	{
		return reinterpret_cast<std::uintptr_t>(_impl->handle);
	}
}
