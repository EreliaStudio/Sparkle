#pragma once

#include "engine/rendering/engine_view.hpp"
#include "simulation/behaviour.hpp"

namespace spk
{
	class RenderingBehaviour : public Behaviour,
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
		using Behaviour::Behaviour;
		using Behaviour::updateState;
		using EngineView::Contributor::updateState;
	};
}
