#include "voxel/model_3d.hpp"

#include <utility>

namespace spk::Voxel
{
	Model3DElement::Model3DElement(std::string name, Geometry geometry, spk::Palette palette) :
		Element(std::move(name)),
		_geometry(std::move(geometry)),
		_palette(std::move(palette))
	{
	}

	const Geometry &Model3DElement::geometry() const noexcept
	{
		return _geometry;
	}

	const spk::Palette &Model3DElement::palette() const noexcept
	{
		return _palette;
	}

	Model3DGraphics::Model3DGraphics(const ElementType &element)
	{
		bind(element.palette());
		bind(element.geometry());
	}
}
