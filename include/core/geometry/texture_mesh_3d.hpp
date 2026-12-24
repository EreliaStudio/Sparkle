#pragma once

#include "core/geometry/mesh.hpp"
#include "core/math/vector2.hpp"
#include "core/math/vector3.hpp"

namespace spk
{
	struct Texture3DVertex
	{
		Vector3 position;
		Vector3 normal;
		Vector2 uv;
	};

	class TextureMesh3D : public Mesh<Texture3DVertex>
	{
	public:
		using Builder = Mesh<Texture3DVertex>::Builder<TextureMesh3D>;
	};
}
