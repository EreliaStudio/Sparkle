#pragma once

#include "geometry/axis_aligned_box.hpp"
#include "rendering/engine/line_renderer_3d.hpp"

namespace spk
{
	class BoundingBoxRenderer : public LineRenderer3D
	{
	public:
		explicit BoundingBoxRenderer(const std::string &name = "Bounding box renderer");

		void bind(const spk::Geometry::AxisAlignedBox &box, RGB color = {1, 1, 1}, bool worldSpace = false);
	};
}
