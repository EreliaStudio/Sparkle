#include "gpu/rendering/window_surface.hpp"

#include <GL/glew.h>

#include <atomic>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

#include "gpu/opengl/gpu_resource_collection.hpp"
#include "kernel/opengl/context.hpp"
#include "kernel/window/window.hpp"

namespace spk
{
	struct WindowSurface::Impl
	{
		WindowIdentifier windowID;
		const UUID identity;
		std::atomic<LifeCycle> lifeCycle = LifeCycle::Pending;
		std::unique_ptr<GPUResourceCollection> gpuResources;
		Kernel::OpenGL::Context context;
		spk::Rect2D geometry;
		Profiler *profiler = nullptr;
		ContractProvider<> destructionSubscribers;
		std::mutex closingMutex;
		std::exception_ptr firstDestructionError;

		explicit Impl(WindowIdentifier windowID, UUID identity) :
			windowID(std::move(windowID)),
			identity(identity),
			gpuResources(std::make_unique<GPUResourceCollection>())
		{
		}

		void recordDestructionError(std::exception_ptr error)
		{
			const std::scoped_lock lock(closingMutex);
			if (!firstDestructionError)
			{
				firstDestructionError = std::move(error);
			}
		}
	};

	WindowSurface::WindowSurface(const WindowIdentifier &windowID) :
		_impl(std::make_unique<Impl>(windowID, UUID::generate()))
	{
	}

	WindowSurface::~WindowSurface() = default;

	WindowLifeCycle WindowSurface::lifeCycle() const noexcept
	{
		return _impl->lifeCycle.load();
	}

	UUID WindowSurface::identity() const noexcept
	{
		return _impl->identity;
	}

	namespace
	{
		void initializeGLEW()
		{
			glewExperimental = GL_TRUE;

			const GLenum result = glewInit();
			if (result != GLEW_OK)
			{
				throw std::runtime_error(
					"Failed to initialize GLEW: " +
					std::string(reinterpret_cast<const char *>(glewGetErrorString(result))));
			}
		}

		void initializeRenderState()
		{
			::glEnable(GL_BLEND);
			::glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
			::glBlendFuncSeparate(
				GL_SRC_ALPHA,
				GL_ONE_MINUS_SRC_ALPHA,
				GL_ONE,
				GL_ONE_MINUS_SRC_ALPHA);
			::glEnable(GL_DEPTH_TEST);
			::glDepthFunc(GL_LEQUAL);
			::glEnable(GL_CULL_FACE);
			::glFrontFace(GL_CCW);
			::glCullFace(GL_BACK);
		}
	}

	void WindowSurface::create(const Kernel::Window &window)
	{
		if (_impl->lifeCycle != LifeCycle::Pending)
		{
			throw std::logic_error("The OpenGL surface cannot be created in its current state");
		}

		try
		{
			_impl->geometry = window.geometry();
			_impl->context.create(window);
			initializeGLEW();
			initializeRenderState();
			_impl->lifeCycle = LifeCycle::Ready;
		} catch (...)
		{
			try
			{
				_impl->context.destroy();
			} catch (...)
			{
			}
			throw;
		}
	}

	void WindowSurface::destroy()
	{
		{
			const std::scoped_lock lock(_impl->closingMutex);
			if (_impl->lifeCycle == LifeCycle::Released || _impl->lifeCycle == LifeCycle::Releasing)
			{
				return;
			}
			_impl->lifeCycle = LifeCycle::Releasing;
		}

		try
		{
			_impl->destructionSubscribers.trigger();
		} catch (...)
		{
			_impl->recordDestructionError(std::current_exception());
		}
		_impl->destructionSubscribers.invalidate();

		if (_impl->context.valid())
		{
			try
			{
				_impl->context.makeCurrent();
				_impl->gpuResources->clear();
			} catch (...)
			{
				_impl->recordDestructionError(std::current_exception());
			}
		}
		try
		{
			_impl->context.destroy();
		} catch (...)
		{
			_impl->recordDestructionError(std::current_exception());
		}

		_impl->lifeCycle = LifeCycle::Released;
		if (_impl->firstDestructionError)
		{
			std::rethrow_exception(std::exchange(_impl->firstDestructionError, {}));
		}
	}

	WindowSurface::DestructionContract WindowSurface::subscribeToDestruction(std::function<void()> callback)
	{
		if (!callback)
		{
			throw std::invalid_argument("Surface destruction callback must not be empty");
		}
		const std::scoped_lock lock(_impl->closingMutex);
		if (_impl->lifeCycle != LifeCycle::Ready)
		{
			throw std::logic_error("Cannot subscribe to destruction of a surface that is not Ready");
		}
		return _impl->destructionSubscribers.subscribe([impl = _impl.get(), callback = std::move(callback)] {
			try
			{
				callback();
			} catch (...)
			{
				impl->recordDestructionError(std::current_exception());
			}
		});
	}

	void WindowSurface::makeCurrent()
	{
		_impl->context.makeCurrent();
	}

	void WindowSurface::setGeometry(const spk::Rect2D &geometry) noexcept
	{
		_impl->geometry = geometry;
	}

	const spk::Rect2D &WindowSurface::geometry() const noexcept
	{
		return _impl->geometry;
	}

	GPUResourceCollection &WindowSurface::_gpuResources()
	{
		return *_impl->gpuResources;
	}

	void WindowSurface::setProfiler(Profiler *profiler) noexcept
	{
		_impl->profiler = profiler;
	}

	Profiler &WindowSurface::profiler() noexcept
	{
		return *_impl->profiler;
	}

	void WindowSurface::present()
	{
		_impl->context.present();
	}
}
