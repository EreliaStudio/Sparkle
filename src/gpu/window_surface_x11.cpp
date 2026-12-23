#include "gpu/window_surface.hpp"
#include "platform/window.hpp"

#include <GL/glew.h>
#include <GL/glx.h>

#include <atomic>
#include <cstdint>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "gpu/opengl/gpu_resource_collection.hpp"

namespace spk
{
	struct WindowSurface::Impl
	{
		using CreateContextAttribs = GLXContext (*)(Display *, GLXFBConfig, GLXContext, Bool, const int *);
		static constexpr int ContextMajorVersionAttribute = 0x2091;
		static constexpr int ContextMinorVersionAttribute = 0x2092;
		static constexpr int ContextFlagsAttribute = 0x2094;
		static constexpr int ContextProfileMaskAttribute = 0x9126;
		static constexpr int ContextDebugBit = 0x0001;
		static constexpr int ContextCoreProfileBit = 0x00000001;

		WindowIdentifier windowID;
		const UUID identity;
		std::atomic<LifeCycle> lifeCycle = LifeCycle::Pending;
		std::unique_ptr<GPUResourceCollection> _gpuResources;
		Display *display = nullptr;
		GLXDrawable drawable = 0;
		GLXContext renderingContext = nullptr;
		spk::Rect2D geometry;
		Profiler *profiler = nullptr;
		ContractProvider<> destructionSubscribers;
		std::mutex closingMutex;
		std::exception_ptr firstDestructionError;

		explicit Impl(WindowIdentifier windowID, UUID identity) :
			windowID(std::move(windowID)),
			identity(identity),
			_gpuResources(std::make_unique<GPUResourceCollection>())
		{
		}

		void acquireWindow(const Platform::Window &frame)
		{
			display = static_cast<Display *>(frame.nativeDisplay());
			const std::uintptr_t handle = frame.handle();
			if (display == nullptr || handle == 0)
			{
				throw std::logic_error("Cannot create an OpenGL surface without a native window");
			}
			drawable = static_cast<GLXDrawable>(handle);
		}

		static GLXFBConfig chooseFBConfig(Display *x11Display, int screen)
		{
			int major = 0;
			int minor = 0;
			if (glXQueryVersion(x11Display, &major, &minor) == False ||
				major < 1 || (major == 1 && minor < 3))
			{
				throw std::runtime_error("GLX 1.3 or newer is required");
			}

			const int attributes[] = {
				GLX_X_RENDERABLE, True, GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, GLX_RENDER_TYPE, GLX_RGBA_BIT, GLX_DOUBLEBUFFER, True, GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, GLX_DEPTH_SIZE, 24, GLX_STENCIL_SIZE, 8, None};
			int count = 0;
			GLXFBConfig *configs = glXChooseFBConfig(x11Display, screen, attributes, &count);
			if (configs == nullptr || count == 0)
			{
				if (configs != nullptr)
				{
					XFree(configs);
				}
				throw std::runtime_error("No compatible GLX framebuffer configuration");
			}

			const VisualID defaultVisual = XVisualIDFromVisual(DefaultVisual(x11Display, screen));
			const int defaultDepth = DefaultDepth(x11Display, screen);
			GLXFBConfig selected = nullptr;
			for (int index = 0; index < count; ++index)
			{
				XVisualInfo *info = glXGetVisualFromFBConfig(x11Display, configs[index]);
				if (info == nullptr)
				{
					continue;
				}
				const bool matches = info->visualid == defaultVisual && info->depth == defaultDepth;
				XFree(info);
				if (matches)
				{
					selected = configs[index];
					break;
				}
			}
			XFree(configs);
			if (selected == nullptr)
			{
				throw std::runtime_error("No GLX framebuffer configuration matches the window visual");
			}
			return selected;
		}

		static CreateContextAttribs loadContextFactory()
		{
			const auto procedure = glXGetProcAddressARB(reinterpret_cast<const GLubyte *>("glXCreateContextAttribsARB"));
			if (procedure == nullptr)
			{
				throw std::runtime_error("GLX_ARB_create_context is not supported");
			}
			return reinterpret_cast<CreateContextAttribs>(procedure);
		}

		GLXContext createRenderingContext(GLXFBConfig configuration, CreateContextAttribs factory)
		{
#ifdef _DEBUG
			constexpr int flags = ContextDebugBit;
#else
			constexpr int flags = 0;
#endif
			constexpr int versions[][2] = {{4, 6}, {4, 5}, {4, 3}};
			for (const auto &version : versions)
			{
				const int attributes[] = {
					ContextMajorVersionAttribute, version[0], ContextMinorVersionAttribute, version[1], ContextProfileMaskAttribute, ContextCoreProfileBit, ContextFlagsAttribute, flags, 0};
				if (GLXContext context = factory(display, configuration, nullptr, True, attributes))
				{
					return context;
				}
			}
			throw std::runtime_error("glXCreateContextAttribsARB failed to create an OpenGL core context");
		}

		void recordDestructionError(std::exception_ptr error)
		{
			const std::scoped_lock lock(closingMutex);
			if (!firstDestructionError)
			{
				firstDestructionError = std::move(error);
			}
		}

		void releaseRenderingContext()
		{
			if (renderingContext == nullptr)
			{
				return;
			}

			if (glXGetCurrentContext() != renderingContext)
			{
				if (glXMakeCurrent(display, drawable, renderingContext) == False)
				{
					throw std::runtime_error("glXMakeCurrent failed while releasing the OpenGL context");
				}
			}

			_gpuResources->clear();

			if (glXMakeCurrent(display, None, nullptr) == False)
			{
				throw std::runtime_error("glXMakeCurrent failed while detaching the OpenGL context");
			}

			glXDestroyContext(display, renderingContext);
			renderingContext = nullptr;
		}

		void cleanupAfterCreationFailure() noexcept
		{
			if (display != nullptr)
			{
				glXMakeCurrent(display, None, nullptr);
				if (renderingContext != nullptr)
				{
					glXDestroyContext(display, renderingContext);
				}
			}
			renderingContext = nullptr;
			drawable = 0;
			display = nullptr;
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

	static void initializeGLEW()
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

	static void initializeRenderState()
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

	void WindowSurface::create(const Platform::Window &frame)
	{
		if (_impl->lifeCycle != LifeCycle::Pending)
		{
			throw std::logic_error("The OpenGL surface cannot be created in its current state");
		}
		try
		{
			_impl->geometry = frame.geometry();
			_impl->acquireWindow(frame);
			const int screen = DefaultScreen(_impl->display);
			const GLXFBConfig configuration = Impl::chooseFBConfig(_impl->display, screen);
			_impl->renderingContext = _impl->createRenderingContext(configuration, Impl::loadContextFactory());
			makeCurrent();

			initializeGLEW();
			initializeRenderState();

			_impl->lifeCycle = LifeCycle::Ready;
		} catch (...)
		{
			_impl->cleanupAfterCreationFailure();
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

		try
		{
			_impl->releaseRenderingContext();
		} catch (...)
		{
			_impl->recordDestructionError(std::current_exception());
		}
		_impl->drawable = 0;
		_impl->display = nullptr;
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
		if (_impl->renderingContext == nullptr)
		{
			throw std::logic_error("Cannot activate an uninitialized OpenGL surface");
		}
		if (glXGetCurrentContext() == _impl->renderingContext && glXGetCurrentDrawable() == _impl->drawable)
		{
			return;
		}
		if (glXMakeCurrent(_impl->display, _impl->drawable, _impl->renderingContext) == False)
		{
			throw std::runtime_error("glXMakeCurrent failed");
		}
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
		return *_impl->_gpuResources;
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
		if (_impl->renderingContext == nullptr || _impl->display == nullptr || _impl->drawable == 0)
		{
			throw std::logic_error("Cannot present an uninitialized OpenGL surface");
		}
		glXSwapBuffers(_impl->display, _impl->drawable);
	}
}
