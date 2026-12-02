#pragma once

#include "engine/transform3d.hpp"
#include "model3d/object.hpp"
#include "rendering/engine/rendering_component.hpp"

namespace spk
{
	template <Model3D::ObjectGraphics TGraphics>
	class Model3DRenderer final : public RenderingComponent3D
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
			_model->buildRenderSnapshot(builder, context.viewProjectionMatrix * owner()->transform().modelMatrix());
		}
	};
}
