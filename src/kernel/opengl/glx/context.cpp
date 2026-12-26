#include "kernel/context.hpp"

#include <GL/glx.h>
#include <GL/glxext.h>
#include <X11/Xlib.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "kernel/window.hpp"
#include "kernel/window/x11/window_internal.hpp"

namespace spk::Kernel::OpenGL
{
	namespace
	{
		using CreateContextAttribs = GLXContext (*)(
			Display *, GLXFBConfig, GLXContext, Bool, const int *);

		constexpr int OpenGLMajorVersion = 4;
		constexpr int OpenGLMinorVersion = 6;

		[[nodiscard]] CreateContextAttribs loadContextFactory(Display *display)
		{
			auto procedure = reinterpret_cast<CreateContextAttribs>(
				::glXGetProcAddressARB(reinterpret_cast<const GLubyte *>("glXCreateContextAttribsARB")));
			if (procedure == nullptr)
			{
				const auto *glxExt = ::glXQueryExtensionsString(display, DefaultScreen(display));
				if (glxExt == nullptr || std::string_view(glxExt).find("GLX_ARB_create_context") == std::string_view::npos)
				{
					throw std::runtime_error("GLX_ARB_create_context is not supported");
				}
				procedure = reinterpret_cast<CreateContextAttribs>(
					::glXGetProcAddressARB(reinterpret_cast<const GLubyte *>("glXCreateContextAttribsARB")));
			}
			if (procedure == nullptr)
			{
				throw std::runtime_error("Unable to load glXCreateContextAttribsARB");
			}
			return procedure;
		}

		[[nodiscard]] GLXFBConfig chooseConfig(Display *display, XID visualId, XWindowAttributes &attributes)
		{
			const int screen = ::XScreenNumberOfScreen(attributes.screen);
			int count = 0;
			GLXFBConfig *configs = ::glXGetFBConfigs(display, screen, &count);
			GLXFBConfig result = nullptr;
			if (configs != nullptr)
			{
				for (int index = 0; index < count; ++index)
				{
					int visual = 0;
					int drawableType = 0;
					int doubleBuffered = 0;
					int red = 0;
					int green = 0;
					int blue = 0;
					int depth = 0;
					int stencil = 0;
					::glXGetFBConfigAttrib(display, configs[index], GLX_VISUAL_ID, &visual);
					::glXGetFBConfigAttrib(display, configs[index], GLX_DRAWABLE_TYPE, &drawableType);
					::glXGetFBConfigAttrib(display, configs[index], GLX_DOUBLEBUFFER, &doubleBuffered);
					::glXGetFBConfigAttrib(display, configs[index], GLX_RED_SIZE, &red);
					::glXGetFBConfigAttrib(display, configs[index], GLX_GREEN_SIZE, &green);
					::glXGetFBConfigAttrib(display, configs[index], GLX_BLUE_SIZE, &blue);
					::glXGetFBConfigAttrib(display, configs[index], GLX_DEPTH_SIZE, &depth);
					::glXGetFBConfigAttrib(display, configs[index], GLX_STENCIL_SIZE, &stencil);
					if ((drawableType & GLX_WINDOW_BIT) != 0 &&
						static_cast<XID>(visual) == visualId &&
						doubleBuffered != 0 &&
						red >= 8 && green >= 8 && blue >= 8 &&
						depth >= 24 && stencil >= 8)
					{
						result = configs[index];
						break;
					}
				}
				::XFree(configs);
			}
			if (result != nullptr)
			{
				return result;
			}

			const int attributesList[] = {
				GLX_X_RENDERABLE, True,
				GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
				GLX_RENDER_TYPE, GLX_RGBA_BIT,
				GLX_RED_SIZE, 8,
				GLX_GREEN_SIZE, 8,
				GLX_BLUE_SIZE, 8,
				GLX_DEPTH_SIZE, 24,
				GLX_STENCIL_SIZE, 8,
				GLX_DOUBLEBUFFER, True,
				None};
			int configCount = 0;
			GLXFBConfig *chosen = ::glXChooseFBConfig(display, screen, attributesList, &configCount);
			if (chosen == nullptr || configCount == 0)
			{
				if (chosen != nullptr)
				{
					::XFree(chosen);
				}
				throw std::runtime_error("Unable to choose a GLX framebuffer configuration");
			}
			result = chosen[0];
			::XFree(chosen);
			return result;
		}

		[[nodiscard]] GLXContext createContext(
			Display *display, GLXFBConfig config, int major, int minor, bool debug)
		{
			const CreateContextAttribs factory = loadContextFactory(display);
			const int debugFlag = debug ? GLX_CONTEXT_DEBUG_BIT_ARB : 0;
			const int attributes[] = {
				GLX_CONTEXT_MAJOR_VERSION_ARB, major,
				GLX_CONTEXT_MINOR_VERSION_ARB, minor,
				GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB,
				GLX_CONTEXT_FLAGS_ARB, debugFlag,
				None};
			return factory(display, config, nullptr, True, attributes);
		}
	}

	struct Context::Impl
	{
		Display *display = nullptr;
		::Window drawable = 0;
		GLXContext context = nullptr;

		~Impl()
		{
			try
			{
				destroy();
			} catch (...)
			{
			}
		}

		void destroy()
		{
			if (context != nullptr)
			{
				if (::glXGetCurrentContext() == context)
				{
					(void)::glXMakeCurrent(display, None, nullptr);
				}
				::glXDestroyContext(display, context);
				context = nullptr;
			}
			drawable = 0;
			display = nullptr;
		}

		[[nodiscard]] bool valid() const noexcept
		{
			return display != nullptr && drawable != 0 && context != nullptr;
		}
	};

	Context::Context() :
		_impl(std::make_unique<Impl>())
	{
	}

	Context::~Context() = default;

	void Context::create(const Window &window)
	{
		if (_impl->context != nullptr)
		{
			throw std::logic_error("The OpenGL context is already created");
		}
		const std::uintptr_t native = window.nativeHandle();
		if (native == 0)
		{
			throw std::logic_error("Cannot create an OpenGL context without a native window");
		}
		Display *display = Platform::currentDisplay();
		if (display == nullptr)
		{
			display = Platform::ensureDisplay();
		}
		_impl->display = display;
		_impl->drawable = static_cast<::Window>(native);

		XWindowAttributes attributes{};
		if (::XGetWindowAttributes(display, _impl->drawable, &attributes) == 0)
		{
			_impl->display = nullptr;
			_impl->drawable = 0;
			throw std::runtime_error("Unable to query the X11 window attributes");
		}
		int errorBase = 0;
		int eventBase = 0;
		if (::glXQueryExtension(display, &errorBase, &eventBase) == 0)
		{
			_impl->display = nullptr;
			_impl->drawable = 0;
			throw std::runtime_error("GLX is not available on this X11 display");
		}

		GLXContext context = nullptr;
		try
		{
			const XID visualId = ::XVisualIDFromVisual(attributes.visual);
			const GLXFBConfig config = chooseConfig(display, visualId, attributes);
			const std::pair<int, int> versions[] = {
				{OpenGLMajorVersion, OpenGLMinorVersion},
				{4, 5},
				{4, 3},
				{3, 3}};
#ifndef NDEBUG
			const bool debugFlags[] = {true, false};
#else
			const bool debugFlags[] = {false};
#endif
			for (const auto &[major, minor] : versions)
			{
				for (const bool debug : debugFlags)
				{
					context = createContext(display, config, major, minor, debug);
					if (context != nullptr)
					{
						break;
					}
				}
				if (context != nullptr)
				{
					break;
				}
			}
			if (context == nullptr)
			{
				throw std::runtime_error("Unable to create an OpenGL 4.x core context");
			}
			if (::glXMakeCurrent(display, _impl->drawable, context) == False)
			{
				::glXDestroyContext(display, context);
				context = nullptr;
				throw std::runtime_error("Unable to activate the OpenGL context");
			}
			_impl->context = context;
		} catch (...)
		{
			if (context != nullptr)
			{
				::glXDestroyContext(display, context);
			}
			_impl->display = nullptr;
			_impl->drawable = 0;
			throw;
		}
	}

	void Context::destroy()
	{
		if (!_impl->valid())
		{
			_impl->drawable = 0;
			_impl->display = nullptr;
			_impl->context = nullptr;
			return;
		}
		_impl->destroy();
	}

	void Context::makeCurrent()
	{
		if (!_impl->valid())
		{
			throw std::logic_error("Cannot activate an uninitialized OpenGL context");
		}
		if (::glXGetCurrentContext() == _impl->context &&
			::glXGetCurrentDrawable() == _impl->drawable)
		{
			return;
		}
		if (::glXMakeCurrent(_impl->display, _impl->drawable, _impl->context) == False)
		{
			throw std::runtime_error("Unable to activate the OpenGL context");
		}
	}

	void Context::present()
	{
		if (!_impl->valid())
		{
			throw std::logic_error("Cannot present an uninitialized OpenGL context");
		}
		::glXSwapBuffers(_impl->display, _impl->drawable);
	}

	bool Context::valid() const noexcept
	{
		return _impl->valid();
	}
}
