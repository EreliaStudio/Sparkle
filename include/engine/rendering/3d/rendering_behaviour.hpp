#pragma once

#include "engine/rendering/engine_view.hpp"
#include "engine/ecs3d/behaviour3d.hpp"

namespace spk
{
	class RenderingBehaviour3D : public Behaviour3D,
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
		using Behaviour3D::Behaviour3D;
		using Behaviour3D::updateState;
		using EngineView::Contributor::updateState;
	};
}
