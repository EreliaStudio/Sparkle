#pragma once

#include "engine/rendering/engine_view.hpp"
#include "engine/ecs2d/entity2d.hpp"

namespace spk
{
	class RenderingEntity2D : public Entity2D,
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
		using EngineView::Contributor::updateState;
		using Entity2D::Entity2D;
		using Entity2D::layers;
		using Entity2D::updateState;
	};
}
