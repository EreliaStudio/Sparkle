#pragma once

#include <utility>

#include "geometry/primitive_mesh.hpp"
#include "simulation/collision/mesh_collider.hpp"
#include "simulation/entity3d.hpp"
#include "simulation/physics/physics_component3d.hpp"

namespace sparkle_test::collision
{
	using Mesh = spk::Geometry::Mesh;
	using Vector3 = spk::Vector3;

	struct Box
	{
		Vector3 center{};
		Vector3 size{1, 1, 1};

		operator Mesh() const
		{
			return spk::Geometry::Primitives::box(center, size);
		}
	};

	struct Sphere
	{
		Vector3 center{};
		float radius = 0.5f;

		operator Mesh() const
		{
			return spk::Geometry::Primitives::sphere(center, radius, 8, 2);
		}
	};

	struct Capsule
	{
		Vector3 center{};
		float radius = 0.5f;
		float halfSegmentLength = 0.5f;

		operator Mesh() const
		{
			return spk::Geometry::Primitives::capsule(center, radius, halfSegmentLength, 8, 2);
		}
	};

	template <typename TShape>
	spk::MeshCollider &addMesh(spk::Entity3D &entity, const TShape &shape, const std::string &name = "Mesh collider")
	{
		auto &collider = entity.addComponent<spk::MeshCollider>(name);
		collider.bind(static_cast<Mesh>(shape));
		return collider;
	}

	template <typename TShape>
	spk::MeshCollider &addPhysicalMesh(spk::Entity3D &entity, const TShape &shape)
	{
		auto &collider = addMesh(entity, shape);
		collider.setGroupMask(spk::PhysicsComponent3D::PhysicsMask);
		return collider;
	}
}
