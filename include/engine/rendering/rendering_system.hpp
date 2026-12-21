#pragma once

#include <utility>

#include "engine/rendering/engine_view.hpp"
#include "simulation/system.hpp"

namespace spk
{
	class RenderingSystem : public System,
							public EngineView::Contributor
	{
	private:
		EngineView::Layers _layers;
		CategoryMask _layerMask;

	protected:
		[[nodiscard]] bool _isAcceptingEvent() const override
		{
			return isActive();
		}

		[[nodiscard]] bool _canUpdateByDevice() const override
		{
			return isActive();
		}

		[[nodiscard]] bool _canContribute() const override
		{
			return isActive();
		}

	public:
		using EngineView::Contributor::updateState;
		using System::System;
		using System::updateState;

		void setLayers(EngineView::Layers layers)
		{
			const auto mask = NamedMaskRegistry::layers().registerNames(layers);
			_layers = std::move(layers);
			_layerMask = mask;
		}

		[[nodiscard]] const EngineView::Layers &layers() const noexcept override
		{
			return _layers;
		}

		[[nodiscard]] CategoryMask effectiveLayerMask() const noexcept override
		{
			return _layerMask;
		}
	};
}
