#include "gpu/opengl/vertex_layouts.hpp"

#include <stdexcept>

#include "core/geometry/color_mesh_2d.hpp"
#include "core/geometry/mesh_3d.hpp"
#include "core/geometry/texture_mesh_2d.hpp"
#include "core/geometry/texture_mesh_3d.hpp"
#include "core/math/vector3.hpp"

namespace spk::MeshVertexLayout
{
	using Type = VertexLayout::Attribute::Type;

	const VertexLayout &color2D()
	{
		static const auto layout = [] {
			VertexLayout result;
			result.addAttribute(0, Type::Float, 2);
			result.addAttribute(1, Type::Float, 1);
			result.addAttribute(2, Type::Float, 4);
			if (result.stride() != sizeof(ColorVertex2D))
			{
				throw std::logic_error("Vertex layout stride does not match the mesh vertex type");
			}
			return result;
		}();
		return layout;
	}

	const VertexLayout &texture2D()
	{
		static const auto layout = [] {
			VertexLayout result;
			result.addAttribute(0, Type::Float, 2);
			result.addAttribute(1, Type::Float, 1);
			result.addAttribute(2, Type::Float, 2);
			if (result.stride() != sizeof(Texture2DVertex))
			{
				throw std::logic_error("Vertex layout stride does not match the mesh vertex type");
			}
			return result;
		}();
		return layout;
	}

	const VertexLayout &texture3D()
	{
		static const auto layout = [] {
			VertexLayout result;
			result.addAttribute(0, Type::Float, 3);
			result.addAttribute(1, Type::Float, 3);
			result.addAttribute(2, Type::Float, 2);
			if (result.stride() != sizeof(Texture3DVertex))
			{
				throw std::logic_error("Vertex layout stride does not match the mesh vertex type");
			}
			return result;
		}();
		return layout;
	}

	const VertexLayout &mesh3D()
	{
		static const auto layout = [] {
			VertexLayout result;
			result.addAttribute(0, Type::Float, 3);
			result.addAttribute(1, Type::Float, 3);
			if (result.stride() != sizeof(Mesh3DVertex))
			{
				throw std::logic_error("Vertex layout stride does not match the mesh vertex type");
			}
			return result;
		}();
		return layout;
	}

	const VertexLayout &shadow()
	{
		static const auto layout = [] {
			VertexLayout result;
			result.addAttribute(0, Type::Float, 3);
			if (result.stride() != sizeof(Vector3))
			{
				throw std::logic_error("Vertex layout stride does not match the mesh vertex type");
			}
			return result;
		}();
		return layout;
	}
}
