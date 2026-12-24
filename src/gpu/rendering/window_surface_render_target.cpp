#include "gpu/rendering/window_surface_render_target.hpp"

#include <GL/glew.h>

#include <stdexcept>
#include <utility>

#include "gpu/rendering/render_context.hpp"

namespace spk
{
	WindowSurface::RenderTarget::RenderTarget(WindowSurface &surface) noexcept :
		_surface(&surface)
	{
	}

	WindowSurface::RenderTarget::RenderTarget(WindowSurface &surface, Framebuffer::Handle framebuffer) :
		_surface(&surface),
		_framebuffer(std::move(framebuffer))
	{
		if (!*_framebuffer)
		{
			throw std::invalid_argument("RenderTarget framebuffer handle cannot be empty");
		}
	}

	WindowSurface::RenderTarget::Type WindowSurface::RenderTarget::type() const noexcept
	{
		return _framebuffer ? Type::Framebuffer : Type::Default;
	}

	WindowSurface &WindowSurface::RenderTarget::surface() const noexcept
	{
		return *_surface;
	}

	Vector2UInt WindowSurface::RenderTarget::size() const noexcept
	{
		return _framebuffer ? (*_framebuffer)->size() : _surface->geometry().size;
	}

	void WindowSurface::RenderTarget::activate(RenderContext &context) const
	{
		if (context.targetSurface != _surface)
		{
			throw std::invalid_argument("RenderTarget belongs to a different surface");
		}
		if (_framebuffer)
		{
			_framebuffer->activate(context);
		}
		else
		{
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
		}
	}

	WindowSurface::RenderTarget WindowSurface::defaultRenderTarget()
	{
		return RenderTarget{*this};
	}
}
