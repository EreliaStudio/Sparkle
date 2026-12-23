#pragma once

#include <cstdint>
#include <memory>

namespace spk::Platform
{
	class WakeEvent final
	{
	private:
		struct Impl;
		std::unique_ptr<Impl> _impl;

	public:
		WakeEvent();
		WakeEvent(const WakeEvent &) = delete;
		WakeEvent(WakeEvent &&) = delete;
		~WakeEvent();

		WakeEvent &operator=(const WakeEvent &) = delete;
		WakeEvent &operator=(WakeEvent &&) = delete;

		void notify() const;
		[[nodiscard]] std::uintptr_t handle() const noexcept;
	};
}
