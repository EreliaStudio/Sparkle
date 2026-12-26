#pragma once

#include "engine/rendering/model3d/object.hpp"
#include "engine/rendering/3d/rendering_component.hpp"
#include "engine/ecs/registry.hpp"
#include "engine/ecs3d/transform3d.hpp"

namespace spk
{
	template <Model3D::ObjectGraphics TGraphics>
	class Model3DRenderer final : public RenderingComponent3D,
								  public Registry<Model3DRenderer<TGraphics>, Simulation *>::Object
	{
	private:
		const Model3D::Object<TGraphics> *_model = nullptr;

	public:
		explicit Model3DRenderer(const std::string &name = "Model 3D renderer") :
			RenderingComponent3D(name)
		{
		}

		// The caller owns the model and keeps it alive until unbound.
		void bind(const Model3D::Object<TGraphics> *model) noexcept
		{
			_model = model;
		}

		[[nodiscard]] const Model3D::Object<TGraphics> *model() const noexcept
		{
			return _model;
		}

		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override
		{
			if (_model == nullptr || owner() == nullptr || !canContribute() || !context.isLayerMaskCompatible(effectiveLayerMask()))
			{
				return;
			}
			if constexpr (!Model3D::SystemObjectGraphics<TGraphics>)
			{
				_model->buildViewRenderSnapshot(builder, owner()->transform().modelMatrix(), context);
			}
		}
	};
}
