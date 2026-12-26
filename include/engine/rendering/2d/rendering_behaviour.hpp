#pragma once

#include "engine/rendering/engine_view.hpp"
#include "engine/ecs2d/behaviour2d.hpp"

namespace spk
{
	class RenderingBehaviour2D : public Behaviour2D,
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
		using Behaviour2D::Behaviour2D;
		using Behaviour2D::updateState;
		using EngineView::Contributor::updateState;
	};
}
