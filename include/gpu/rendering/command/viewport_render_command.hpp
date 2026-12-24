#pragma once

#include "gpu/rendering/render_command.hpp"
#include "core/math/rect2d.hpp"

namespace spk
{
	class ViewportRenderCommand final : public RenderCommand
	{
	private:
		Rect2D _viewport;

	public:
		explicit ViewportRenderCommand(const Rect2D &viewport);
		void execute(RenderContext &renderContext) const override;
	};
}