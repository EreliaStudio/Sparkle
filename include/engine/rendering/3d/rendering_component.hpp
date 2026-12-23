#pragma once

#include "engine/rendering/engine_view.hpp"
#include "engine/ecs3d/component3d.hpp"

namespace spk
{
	class RenderingComponent3D : public Component3D,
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
		using Component3D::Component3D;
		using EngineView::Contributor::updateState;
	};
}
