#pragma once

#include "gpu/rendering/render_command.hpp"
#include "core/math/rect2d.hpp"

namespace spk
{
	class ScissorRenderCommand final : public RenderCommand
	{
	private:
		Rect2D _scissor;

	public:
		explicit ScissorRenderCommand(const Rect2D &scissor);
		void execute(RenderContext &renderContext) const override;
	};
}