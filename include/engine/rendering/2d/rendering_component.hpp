#pragma once

#include "engine/rendering/engine_view.hpp"
#include "engine/ecs2d/component2d.hpp"

namespace spk
{
	class RenderingComponent2D : public Component2D,
								 public EngineView::Contributor
	{
	protected:
		[[nodiscard]] bool _isAcceptingEvent() const override
		{
			return isEffectivelyActive();
		}

		[[nodiscard]] bool _canUpdateByDevice() const override
		{
			return isEffectivelyActive();
		}

		[[nodiscard]] bool _canContribute() const override
		{
			return isEffectivelyActive();
		}

	public:
		using Component2D::Component2D;
		using EngineView::Contributor::updateState;
	};
}
