#pragma once

#include "core/geometry/geometric_mesh.hpp"
#include "core/math/matrix.hpp"

namespace spk::Geometry
{
	// Binary, double-sided surface intersection. Containment without a shared
	// surface is not an intersection. Empty meshes never intersect.
	[[nodiscard]] bool intersects(const Mesh &a, const Matrix4x4 &aTransform, const Mesh &b, const Matrix4x4 &bTransform);
}
