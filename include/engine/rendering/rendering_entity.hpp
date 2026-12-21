#pragma once

#include "engine/rendering/engine_view.hpp"
#include "simulation/entity.hpp"
#include "simulation/entity2d.hpp"
#include "simulation/entity3d.hpp"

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
