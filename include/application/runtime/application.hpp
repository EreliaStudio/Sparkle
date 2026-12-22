#pragma once

#include <cstdlib>
#include <memory>

#include "application/window/window.hpp"
#include "core/threading/task.hpp"

namespace spk
{
	class Application
	{
	private:
		struct Channels;

		template <typename TType>
		class Runtime;

		class PlatformRuntime;
		class UpdateRuntime;
		class RenderRuntime;
		class Impl;

		std::unique_ptr<Impl> _impl;

	public:
		Application();
		Application(const Application &) = delete;
		Application(Application &&) = delete;
		~Application();

		Application &operator=(const Application &) = delete;
		Application &operator=(Application &&) = delete;

		[[nodiscard]] Window &window(const WindowIdentifier &identifier);
		[[nodiscard]] const Window &window(const WindowIdentifier &identifier) const;
		Window &createWindow(const WindowIdentifier &identifier, const Window::Configuration &configuration);
		[[nodiscard]] Task<void>::Answer closeWindow(const WindowIdentifier &identifier);
		void quit(int exitCode = EXIT_SUCCESS);
		int run();
	};
}
