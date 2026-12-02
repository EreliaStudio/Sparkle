#pragma once

#include "geometry/mesh.hpp"
#include "math/vector3.hpp"

namespace spk::Geometry
{
	class MeshOptimizer
	{
	public:
		[[nodiscard]] static spk::Mesh<Vector3> optimize(const spk::Mesh<Vector3> &source);
	};
}
