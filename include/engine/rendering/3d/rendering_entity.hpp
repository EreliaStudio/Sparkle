#pragma once

#include "engine/rendering/engine_view.hpp"
#include "engine/ecs3d/entity3d.hpp"

namespace spk
{
	class RenderingEntity3D : public Entity3D,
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
		using Entity3D::Entity3D;
		using Entity3D::layers;
		using Entity3D::updateState;
	};
}
