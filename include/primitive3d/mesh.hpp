#pragma once

#include "geometry/texture_mesh_3d.hpp"

namespace spk::Primitive3D
{
	[[nodiscard]] TextureMesh3D boxMesh(const Vector3 &center, const Vector3 &size);
	[[nodiscard]] TextureMesh3D cubeMesh(const Vector3 &center, float side);
	[[nodiscard]] TextureMesh3D sphereMesh(const Vector3 &center, float radius);
	[[nodiscard]] TextureMesh3D capsuleMesh(const Vector3 &center, float radius, float halfSegmentLength);
	[[nodiscard]] TextureMesh3D cylinderMesh(const Vector3 &center, float radius, float height);
	[[nodiscard]] TextureMesh3D coneMesh(const Vector3 &center, float radius, float height);
	[[nodiscard]] TextureMesh3D pyramidMesh(const Vector3 &center, const Vector3 &size);
}
