#include "engine/rendering/voxel/model_3d.hpp"

#include <utility>

#include "core/base/exception.hpp"
#include "engine/voxel/mesher.hpp"

namespace spk::Voxel
{
	Model3DElement::Model3DElement(std::string name, Geometry geometry, spk::Palette palette) :
		Element(std::move(name)),
		_geometry(std::move(geometry)),
		_palette(std::move(palette))
	{
		for (const auto *surface : {&_geometry.opaqueMesh(), &_geometry.transparentMesh()})
		{
			if (!surface->empty())
			{
				addCollisionGeometry(spk::Geometry::Mesh::optimizedFrom(*surface, [](const Geometry::Vertex &vertex) {
					return vertex.position;
				}));
			}
		}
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

	namespace
	{
		bool containsElement(const spk::Model3D::Blueprint::Element &root, const spk::Model3D::Blueprint::Element &target)
		{
			if (&root == &target)
			{
				return true;
			}
			for (const auto &point : root.attachmentPoints())
			{
				if (point.child() != nullptr && containsElement(*point.child(), target))
				{
					return true;
				}
			}
			return false;
		}
	}

	void Model3DBlueprint::Builder::_ensureConfigurable() const
	{
		if (_started)
		{
			throw spk::Exception("Voxel Model3DBlueprint: configuration is fixed after creating the root");
		}
	}

	void Model3DBlueprint::Builder::_ensureBound() const
	{
		if (!_definitions || !_palette)
		{
			throw spk::Exception("Voxel Model3DBlueprint: bind definitions and palette before creating elements");
		}
	}

	void Model3DBlueprint::Builder::bind(const Definition::Registry &definitions)
	{
		_ensureConfigurable();
		_definitions = definitions;
	}

	void Model3DBlueprint::Builder::bind(const spk::Palette &palette)
	{
		_ensureConfigurable();
		_palette = palette;
	}

	Model3DElement &Model3DBlueprint::Builder::setRoot(std::string name, const Volume &volume)
	{
		_ensureConfigurable();
		_ensureBound();
		auto &root = _builder.setRoot<Model3DElement>(std::move(name), volume, *_palette, *_definitions);
		_started = true;
		return root;
	}

	Model3DElement &Model3DBlueprint::Builder::attach(Model3DElement &parent, const std::string &attachment, std::string name, const Volume &volume)
	{
		_ensureBound();
		if (!containsElement(_builder.root(), parent))
		{
			throw spk::Exception("Voxel Model3DBlueprint: parent does not belong to this builder");
		}
		return parent.attach<Model3DElement>(attachment, std::move(name), volume, *_palette, *_definitions);
	}

	spk::Model3D::Blueprint Model3DBlueprint::Builder::build()
	{
		auto blueprint = _builder.build();
		_definitions.reset();
		_palette.reset();
		return blueprint;
	}

	Model3DGraphics::Model3DGraphics(const ElementType &element)
	{
		bind(element.palette());
		bind(element.geometry());
	}
}
