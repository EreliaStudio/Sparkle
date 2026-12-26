#pragma once

#include "core/geometry/mesh.hpp"
#include "core/math/vector3.hpp"

namespace spk
{
	struct Mesh3DVertex
	{
		Vector3 position;
		Vector3 normal;
	};

	class Mesh3D : public Mesh<Mesh3DVertex>
	{
	public:
		using Builder = Mesh<Mesh3DVertex>::Builder<Mesh3D>;
	};
}
