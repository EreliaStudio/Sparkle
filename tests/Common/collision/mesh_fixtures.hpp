#pragma once

#include <utility>

#include "collision/mesh_collider.hpp"
#include "engine/entity3d.hpp"
#include "geometry/primitive_mesh.hpp"

namespace sparkle_test::collision
{
	using spk::Geometry::Mesh;
	using spk::Geometry::Primitives::box;
	using spk::Geometry::Primitives::capsule;
	using spk::Geometry::Primitives::sphere;
	using spk::Vector3;

	struct Box
	{
		Vector3 center{};
		Vector3 size{1, 1, 1};

		operator Mesh() const
		{
			return box(center, size);
		}
	};

	struct Sphere
	{
		Vector3 center{};
		float radius = 0.5f;

		operator Mesh() const
		{
			return sphere(center, radius, 8, 2);
		}
	};

	struct Capsule
	{
		Vector3 center{};
		float radius = 0.5f;
		float halfSegmentLength = 0.5f;

		operator Mesh() const
		{
			return capsule(center, radius, halfSegmentLength, 8, 2);
		}
	};

	template <typename TShape>
	spk::MeshCollider &addMesh(spk::Entity3D &entity, const TShape &shape, const std::string &name = "Mesh collider")
	{
		auto &collider = entity.addComponent<spk::MeshCollider>(name);
		collider.bind(static_cast<Mesh>(shape));
		return collider;
	}
}
