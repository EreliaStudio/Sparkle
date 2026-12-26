#pragma once

#include "engine/rendering/3d/line_renderer_3d.hpp"

namespace spk
{
	// Debug view of actual collider mesh edges, not their bounding boxes.
	class ColliderRenderer final : public LineRenderer3D
	{
	private:
		RGB _color{0.1f, 0.8f, 1};

	public:
		explicit ColliderRenderer(const std::string &name = "Collider renderer");
		void setColor(RGB color);
		[[nodiscard]] const RGB &color() const noexcept;
		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override;
	};
}
