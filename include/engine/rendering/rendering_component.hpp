#pragma once

#include "engine/rendering/engine_view.hpp"
#include "engine/ecs/component.hpp"

namespace spk
{
	class RenderingComponent : public Component,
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
		using Component::Component;
		using EngineView::Contributor::updateState;
	};
}
