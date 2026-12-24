#pragma once

#include <memory>

namespace spk::Kernel
{
	class Window;
}

namespace spk::Kernel::OpenGL
{
	class Context final
	{
	private:
		struct Impl;
		std::unique_ptr<Impl> _impl;

	public:
		Context();
		Context(const Context &) = delete;
		Context(Context &&) = delete;
		~Context();

		Context &operator=(const Context &) = delete;
		Context &operator=(Context &&) = delete;

		void create(const Window &window);
		void destroy();
		void makeCurrent();
		void present();
		[[nodiscard]] bool valid() const noexcept;
	};
}
