#pragma once

#include <X11/Xlib.h>

namespace spk::Kernel::Platform
{
	[[nodiscard]] Display *ensureDisplay();
	[[nodiscard]] Display *currentDisplay() noexcept;
	[[nodiscard]] bool hasPendingEvents() noexcept;
	void dispatchPendingEvents() noexcept;
	[[nodiscard]] int connectionFd() noexcept;
}
