#pragma once

#include <cstdint>
#include <memory>

#include "core/geometry/mesh.hpp"
#include "core/math/vector2.hpp"
#include "core/base/color.hpp"

namespace spk
{
	struct ColorVertex2D
	{
		Vector2 position;
		float depth;
		Color color;
	};

	class ColorMesh2D : public Mesh<ColorVertex2D>
	{
	public:
		using Builder = Mesh<ColorVertex2D>::Builder<ColorMesh2D>;
	};
}
