#pragma once

#include <optional>

#include "gpu/opengl/framebuffer.hpp"
#include "gpu/rendering/window_surface.hpp"
#include "core/math/vector2.hpp"

namespace spk
{
	struct RenderContext;

	class WindowSurface::RenderTarget final
	{
	public:
		enum class Type
		{
			Default,
			Framebuffer
		};

	private:
		WindowSurface *_surface;
		std::optional<Framebuffer::Handle> _framebuffer;

	public:
		explicit RenderTarget(WindowSurface &surface) noexcept;
		RenderTarget(WindowSurface &surface, Framebuffer::Handle framebuffer);

		[[nodiscard]] Type type() const noexcept;
		[[nodiscard]] WindowSurface &surface() const noexcept;
		[[nodiscard]] Vector2UInt size() const noexcept;
		void activate(RenderContext &context) const;
	};
}
