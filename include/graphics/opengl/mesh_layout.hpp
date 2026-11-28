#pragma once

#include <memory>

#include "geometry/mesh.hpp"
#include "graphics/opengl/layout_buffer.hpp"

namespace spk
{
	// Graphics-side layouts are shared by all copies of the same CPU mesh.
	// The owning handle retains the GPU state and its CPU publications independently of the mesh.
	class MeshLayout
	{
	public:
		[[nodiscard]] static std::shared_ptr<const LayoutBuffer> obtain(const MeshData &mesh);

		template <typename TVertex>
		[[nodiscard]] static std::shared_ptr<const LayoutBuffer> obtain(const Mesh<TVertex> &mesh)
		{
			return obtain(mesh.content());
		}
	};
}
