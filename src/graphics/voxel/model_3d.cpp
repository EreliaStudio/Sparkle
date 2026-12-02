#include "voxel/model_3d.hpp"

#include <utility>

#include "voxel/mesher.hpp"

namespace spk::Voxel
{
	Model3DElement::Model3DElement(std::string name, Geometry geometry, spk::Palette palette) :
		Element(std::move(name)),
		_geometry(std::move(geometry)),
		_palette(std::move(palette))
	{
	}

	Model3DElement::Model3DElement(std::string name, const Volume &volume, spk::Palette palette, const Definition::Registry &definitions) :
		Model3DElement(std::move(name), Mesher().bake(volume, definitions), std::move(palette))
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
