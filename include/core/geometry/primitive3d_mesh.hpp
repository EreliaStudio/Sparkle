#pragma once

#include "core/geometry/mesh_3d.hpp"

namespace spk::Primitive3D
{
	[[nodiscard]] Mesh3D boxMesh(const Vector3 &center, const Vector3 &size);
	[[nodiscard]] Mesh3D cubeMesh(const Vector3 &center, float side);
	[[nodiscard]] Mesh3D sphereMesh(const Vector3 &center, float radius);
	[[nodiscard]] Mesh3D capsuleMesh(const Vector3 &center, float radius, float halfSegmentLength);
	[[nodiscard]] Mesh3D sphereMesh(const Vector3 &center, float radius, int segments, int hemisphereRings);
	[[nodiscard]] Mesh3D capsuleMesh(const Vector3 &center, float radius, float halfSegmentLength, int segments, int hemisphereRings);
	[[nodiscard]] Mesh3D cylinderMesh(const Vector3 &center, float radius, float height);
	[[nodiscard]] Mesh3D coneMesh(const Vector3 &center, float radius, float height);
	[[nodiscard]] Mesh3D pyramidMesh(const Vector3 &center, const Vector3 &size);
}
