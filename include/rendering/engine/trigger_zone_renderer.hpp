#pragma once

#include "rendering/engine/line_renderer_3d.hpp"

namespace spk
{
	// Debug view of actual Trigger-group mesh edges, not their bounding boxes.
	class TriggerZoneRenderer final : public LineRenderer3D
	{
	private:
		RGB _color{0.1f, 0.8f, 1};

	public:
		explicit TriggerZoneRenderer(const std::string &name = "Trigger zone renderer");
		void setColor(RGB color);
		[[nodiscard]] const RGB &color() const noexcept;
		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override;
	};
}
