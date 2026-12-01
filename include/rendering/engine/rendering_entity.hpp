#pragma once

#include "engine/entity.hpp"
#include "engine/entity2d.hpp"
#include "engine/entity3d.hpp"
#include "rendering/engine/engine_view.hpp"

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
		using Entity::setLayers;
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
		using Entity2D::setLayers;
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
		using Entity3D::setLayers;
		using Entity3D::updateState;
	};
}
