#pragma once

#include <string>
#include <utility>

#include "engine/rendering/model3d/renderer.hpp"
#include "engine/rendering/3d/color_mesh_3d_renderer.hpp"

namespace spk
{
	class ColorMeshModelElement final : public Model3D::Blueprint::Element
	{
	private:
		Mesh3D _mesh;
		RGB _color;

	public:
		ColorMeshModelElement(std::string name, Mesh3D mesh, RGB color = {1, 1, 1}) :
			Element(std::move(name)),
			_mesh(std::move(mesh)),
			_color(color)
		{
			if (!_mesh.empty())
			{
				addCollisionGeometry(Geometry::Mesh::optimizedFrom(_mesh, [](const Mesh3DVertex &vertex) {
					return vertex.position;
				}));
			}
		}

		[[nodiscard]] const Mesh3D &mesh() const noexcept
		{
			return _mesh;
		}

		[[nodiscard]] const RGB &color() const noexcept
		{
			return _color;
		}
	};

	class ColorMeshModelGraphics final : public ColorMesh3DGraphics
	{
	public:
		using ElementType = ColorMeshModelElement;

		explicit ColorMeshModelGraphics(const ElementType &element)
		{
			bind(element.mesh());
			setColor(element.color());
		}
	};

	using ColorMeshModel3D = Model3D::Object<ColorMeshModelGraphics>;
	using ColorMeshModel3DRenderer = Model3DRenderer<ColorMeshModelGraphics>;
}
