#pragma once

#include <variant>

#include "geometry/geometric_mesh.hpp"
#include "math/vector3.hpp"

namespace spk::CollisionGeometry
{
	struct Box
	{
		Vector3 center{};
		Vector3 size{1, 1, 1};
	};

	struct Sphere
	{
		Vector3 center{};
		float radius = 0.5f;
	};

	struct Capsule
	{
		Vector3 center{};
		float radius = 0.5f;
		float halfSegmentLength = 0.5f;
	};

	using Shape = std::variant<Box, Sphere, Capsule, Geometry::Mesh>;
}
