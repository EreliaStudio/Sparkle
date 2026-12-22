#include "application/runtime/application.hpp"

#include "application/runtime/application_internal.hpp"

namespace spk
{
	Application::Application() :
		_impl(std::make_unique<Impl>())
	{
	}
	Application::~Application() = default;

	Window &Application::window(const WindowIdentifier &identifier)
	{
		return _impl->window(identifier);
	}

	const Window &Application::window(const WindowIdentifier &identifier) const
	{
		return _impl->window(identifier);
	}

	Window &Application::createWindow(const WindowIdentifier &identifier, const Window::Configuration &configuration)
	{
		return _impl->createWindow(identifier, configuration);
	}

	Task<void>::Answer Application::closeWindow(const WindowIdentifier &identifier)
	{
		return _impl->closeWindow(identifier);
	}

	void Application::quit(int exitCode)
	{
		_impl->quit(exitCode);
	}

	int Application::run()
	{
		return _impl->run();
	}
}
