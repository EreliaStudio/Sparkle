#pragma once

#include "engine/rendering/engine_view.hpp"
#include "simulation/entity.hpp"

namespace spk
{
	class RenderingEntity : public Entity,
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
		using Entity::Entity;
		using Entity::layers;
		using Entity::updateState;
	};
}
