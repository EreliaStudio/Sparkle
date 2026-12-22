#include "kernel/opengl/context.hpp"

#include "kernel/window/window.hpp"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>
#include <GL/glew.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace spk::Kernel::OpenGL
{
	namespace
	{
		using CreateContextAttribs = HGLRC(WINAPI *)(HDC, HGLRC, const int *);

		constexpr int OpenGLMajorVersion = 4;
		constexpr int OpenGLMinorVersion = 6;
		constexpr int ContextMajorVersionAttribute = 0x2091;
		constexpr int ContextMinorVersionAttribute = 0x2092;
		constexpr int ContextFlagsAttribute = 0x2094;
		constexpr int ContextProfileMaskAttribute = 0x9126;
		constexpr int ContextDebugBit = 0x0001;
		constexpr int ContextCoreProfileBit = 0x00000001;

		[[noreturn]] void throwLastError(std::string_view operation)
		{
			throw std::system_error(
				static_cast<int>(::GetLastError()),
				std::system_category(),
				std::string(operation));
		}

		[[nodiscard]] bool isValidProcedure(PROC procedure) noexcept
		{
			return procedure != nullptr && procedure != reinterpret_cast<PROC>(1) &&
				   procedure != reinterpret_cast<PROC>(2) && procedure != reinterpret_cast<PROC>(3) &&
				   procedure != reinterpret_cast<PROC>(-1);
		}

		[[nodiscard]] PIXELFORMATDESCRIPTOR pixelFormatDescriptor() noexcept
		{
			PIXELFORMATDESCRIPTOR result{};
			result.nSize = sizeof(result);
			result.nVersion = 1;
			result.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
			result.iPixelType = PFD_TYPE_RGBA;
			result.cColorBits = 32;
			result.cDepthBits = 24;
			result.cStencilBits = 8;
			result.iLayerType = PFD_MAIN_PLANE;
			return result;
		}

		[[nodiscard]] CreateContextAttribs loadContextFactory()
		{
			const PROC procedure = ::wglGetProcAddress("wglCreateContextAttribsARB");
			if (!isValidProcedure(procedure))
			{
				throw std::runtime_error("WGL_ARB_create_context is not supported");
			}
			return reinterpret_cast<CreateContextAttribs>(procedure);
		}

		[[nodiscard]] HGLRC createRenderingContext(HDC deviceContext)
		{
#ifdef _DEBUG
			constexpr int flags = ContextDebugBit;
#else
			constexpr int flags = 0;
#endif
			const int attributes[] = {
				ContextMajorVersionAttribute,
				OpenGLMajorVersion,
				ContextMinorVersionAttribute,
				OpenGLMinorVersion,
				ContextProfileMaskAttribute,
				ContextCoreProfileBit,
				ContextFlagsAttribute,
				flags,
				0};
			HGLRC result = loadContextFactory()(deviceContext, nullptr, attributes);
			if (result == nullptr)
			{
				throwLastError("wglCreateContextAttribsARB");
			}
			return result;
		}
	}

	struct Context::Impl
	{
		HWND windowHandle = nullptr;
		HDC deviceContext = nullptr;
		HGLRC renderingContext = nullptr;

		void acquireDeviceContext(const Window &window)
		{
			windowHandle = reinterpret_cast<HWND>(window.nativeHandle());
			if (windowHandle == nullptr)
			{
				throw std::logic_error("Cannot create an OpenGL context without a native window");
			}
			deviceContext = ::GetDC(windowHandle);
			if (deviceContext == nullptr)
			{
				throwLastError("GetDC");
			}
		}

		void setPixelFormat()
		{
			const PIXELFORMATDESCRIPTOR descriptor = pixelFormatDescriptor();
			const int format = ::ChoosePixelFormat(deviceContext, &descriptor);
			if (format == 0)
			{
				throwLastError("ChoosePixelFormat");
			}
			if (::SetPixelFormat(deviceContext, format, &descriptor) == FALSE)
			{
				throwLastError("SetPixelFormat");
			}
		}

		[[nodiscard]] HGLRC createBootstrapContext()
		{
			HGLRC result = ::wglCreateContext(deviceContext);
			if (result == nullptr)
			{
				throwLastError("wglCreateContext");
			}
			if (::wglMakeCurrent(deviceContext, result) == FALSE)
			{
				::wglDeleteContext(result);
				throwLastError("wglMakeCurrent");
			}
			return result;
		}

		void destroyBootstrapContext(HGLRC context)
		{
			if (::wglMakeCurrent(nullptr, nullptr) == FALSE)
			{
				throwLastError("wglMakeCurrent");
			}
			if (::wglDeleteContext(context) == FALSE)
			{
				throwLastError("wglDeleteContext");
			}
		}

		void releaseDeviceContext() noexcept
		{
			if (deviceContext != nullptr && windowHandle != nullptr)
			{
				::ReleaseDC(windowHandle, deviceContext);
			}
			deviceContext = nullptr;
			windowHandle = nullptr;
		}

		void cleanupAfterCreationFailure(HGLRC bootstrap) noexcept
		{
			::wglMakeCurrent(nullptr, nullptr);
			if (renderingContext != nullptr)
			{
				::wglDeleteContext(renderingContext);
			}
			if (bootstrap != nullptr)
			{
				::wglDeleteContext(bootstrap);
			}
			renderingContext = nullptr;
			releaseDeviceContext();
		}
	};

	Context::Context() :
		_impl(std::make_unique<Impl>())
	{
	}

	Context::~Context()
	{
		try
		{
			destroy();
		} catch (...)
		{
		}
	}

	void Context::create(const Window &window)
	{
		if (_impl->renderingContext != nullptr)
		{
			throw std::logic_error("The OpenGL context is already created");
		}

		HGLRC bootstrap = nullptr;
		try
		{
			_impl->acquireDeviceContext(window);
			_impl->setPixelFormat();
			bootstrap = _impl->createBootstrapContext();
			_impl->renderingContext = createRenderingContext(_impl->deviceContext);
			_impl->destroyBootstrapContext(bootstrap);
			bootstrap = nullptr;

			if (::wglMakeCurrent(_impl->deviceContext, _impl->renderingContext) == FALSE)
			{
				throwLastError("wglMakeCurrent");
			}
		} catch (...)
		{
			_impl->cleanupAfterCreationFailure(bootstrap);
			throw;
		}
	}

	void Context::destroy()
	{
		if (_impl->renderingContext == nullptr && _impl->deviceContext == nullptr)
		{
			return;
		}

		if (_impl->renderingContext != nullptr)
		{
			if (::wglGetCurrentContext() != _impl->renderingContext)
			{
				if (_impl->deviceContext != nullptr &&
					::wglMakeCurrent(_impl->deviceContext, _impl->renderingContext) == FALSE)
				{
					throwLastError("wglMakeCurrent");
				}
			}
			if (::wglMakeCurrent(nullptr, nullptr) == FALSE)
			{
				throwLastError("wglMakeCurrent");
			}
			if (::wglDeleteContext(_impl->renderingContext) == FALSE)
			{
				throwLastError("wglDeleteContext");
			}
			_impl->renderingContext = nullptr;
		}
		_impl->releaseDeviceContext();
	}

	void Context::makeCurrent()
	{
		if (_impl->renderingContext == nullptr || _impl->deviceContext == nullptr)
		{
			throw std::logic_error("Cannot activate an uninitialized OpenGL context");
		}
		if (::wglGetCurrentContext() == _impl->renderingContext &&
			::wglGetCurrentDC() == _impl->deviceContext)
		{
			return;
		}
		if (::wglMakeCurrent(_impl->deviceContext, _impl->renderingContext) == FALSE)
		{
			throwLastError("wglMakeCurrent");
		}
	}

	void Context::present()
	{
		if (_impl->deviceContext == nullptr)
		{
			throw std::logic_error("Cannot present an uninitialized OpenGL context");
		}
		if (::SwapBuffers(_impl->deviceContext) == FALSE)
		{
			throwLastError("SwapBuffers");
		}
	}

	bool Context::valid() const noexcept
	{
		return _impl->renderingContext != nullptr && _impl->deviceContext != nullptr;
	}
}
