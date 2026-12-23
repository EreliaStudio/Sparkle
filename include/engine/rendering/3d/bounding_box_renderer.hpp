#pragma once

#include "engine/rendering/3d/line_renderer_3d.hpp"
#include "core/geometry/axis_aligned_box.hpp"

namespace spk
{
	class BoundingBoxRenderer : public LineRenderer3D
	{
	public:
		explicit BoundingBoxRenderer(const std::string &name = "Bounding box renderer");

		void bind(const spk::Geometry::AxisAlignedBox &box, RGB color = {1, 1, 1}, bool worldSpace = false);
	};
}
