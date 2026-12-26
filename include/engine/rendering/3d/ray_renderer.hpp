#pragma once

#include <optional>

#include "engine/rendering/3d/rendering_component.hpp"
#include "core/geometry/ray.hpp"
#include "core/base/color.hpp"

namespace spk
{
	// Debug rendering of a world-space ray, independent of the owner's transform.
	// Bind a shorter display distance for rays with impractically large lengths.
	class RayRenderer : public RenderingComponent3D
	{
	private:
		struct Segment
		{
			Vector3 start;
			Vector3 end;
		};
		std::optional<Segment> _segment;
		RGB _color{1, 1, 1};

	public:
		explicit RayRenderer(const std::string &name = "Ray renderer");

		void bind(const Geometry::Ray &ray);
		void bind(const Geometry::Ray &ray, double maximumDisplayDistance);
		void clear() noexcept;
		void setColor(RGB color);
		[[nodiscard]] const RGB &color() const noexcept;
		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override;
	};
}
