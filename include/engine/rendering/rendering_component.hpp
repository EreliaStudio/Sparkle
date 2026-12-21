#pragma once

#include "engine/rendering/engine_view.hpp"
#include "simulation/component.hpp"
#include "simulation/component2d.hpp"
#include "simulation/component3d.hpp"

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

	class RenderingComponent2D : public Component2D,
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
		using Component2D::Component2D;
		using EngineView::Contributor::updateState;
	};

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
