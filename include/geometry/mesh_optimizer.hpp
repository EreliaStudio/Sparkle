#pragma once

#include "geometry/geometric_mesh.hpp"

namespace spk::Geometry
{
	class MeshOptimizer
	{
	public:
		[[nodiscard]] static Mesh optimize(const spk::Mesh<Vector3> &source);
	};
}
