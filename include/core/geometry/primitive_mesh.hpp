#pragma once

#include "core/geometry/geometric_mesh.hpp"

namespace spk::Geometry::Primitives
{
	// All factories return indexed, outward-oriented triangle surfaces.
	// Curved surfaces are faceted approximations, never analytic colliders.
	[[nodiscard]] Mesh box(const Vector3 &center, const Vector3 &size);
	[[nodiscard]] Mesh cube(const Vector3 &center, float side);
	[[nodiscard]] Mesh sphere(const Vector3 &center, float radius, int segments = 32, int hemisphereRings = 8);
	[[nodiscard]] Mesh capsule(const Vector3 &center, float radius, float halfSegmentLength, int segments = 32, int hemisphereRings = 8);
}
