#pragma once

#include <memory>

#include "engine/rendering/engine_view.hpp"
#include "gpu/rendering/render_command.hpp"
#include "core/math/rect2d.hpp"

namespace spk
{
	class DrawEngineViewCommand final : public RenderCommand
	{
	private:
		std::shared_ptr<EngineView::Output> _output;
		Rect2D _rectangle;

	public:
		DrawEngineViewCommand(std::shared_ptr<EngineView::Output> output, Rect2D rectangle);
		void execute(RenderContext &context) const override;
	};
}
