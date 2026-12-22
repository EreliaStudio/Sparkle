#include "engine/rendering/3d/bounding_box_renderer.hpp"

#include <stdexcept>
#include <utility>

namespace spk
{
	BoundingBoxRenderer::BoundingBoxRenderer(const std::string &name) :
		LineRenderer3D(name)
	{
	}

	void BoundingBoxRenderer::bind(const spk::Geometry::AxisAlignedBox &box, RGB color, bool worldSpace)
	{
		if (!box.isValid())
		{
			throw std::invalid_argument("BoundingBoxRenderer requires valid bounds");
		}
		Mesh3D::Builder builder;
		for (unsigned int corner = 0; corner < 8; ++corner)
		{
			(void)builder.addVertex({{corner & 1 ? box.maximum.x : box.minimum.x, corner & 2 ? box.maximum.y : box.minimum.y, corner & 4 ? box.maximum.z : box.minimum.z}, {}});
		}
		for (unsigned int corner = 0; corner < 8; ++corner)
		{
			for (unsigned int axis = 1; axis < 8; axis *= 2)
			{
				if ((corner & axis) == 0)
				{
					builder.addIndex(corner);
					builder.addIndex(corner | axis);
				}
			}
		}
		LineRenderer3D::bind({{std::move(builder).build(), color}}, worldSpace);
	}
}
