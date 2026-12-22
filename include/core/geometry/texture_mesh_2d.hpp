#pragma once

#include <cstdint>
#include <memory>

#include "core/geometry/mesh.hpp"
#include "core/math/vector2.hpp"

namespace spk
{
	struct Texture2DVertex
	{
		Vector2 position;
		float depth;
		Vector2 uv;
	};

	class TextureMesh2D : public Mesh<Texture2DVertex>
	{
	public:
		using Builder = Mesh<Texture2DVertex>::Builder<TextureMesh2D>;
	};
}
