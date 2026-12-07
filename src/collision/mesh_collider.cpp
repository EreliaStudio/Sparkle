#include "collision/mesh_collider.hpp"

#include "mesh_contact.hpp"

#include <stdexcept>
#include <utility>

namespace spk
{
	MeshCollider::MeshCollider(const std::string &name) :
		Collider(name)
	{
	}

	void MeshCollider::bind(Geometry::Mesh mesh)
	{
		_mesh = mesh.indexCount() == 0 ? Geometry::Mesh{} : MeshContact::prepare(std::move(mesh));
		_notifyEdition();
	}

	void MeshCollider::bind(Geometry::MeshBVH mesh)
	{
		_mesh = MeshContact::prepare(std::move(mesh));
		_notifyEdition();
	}

	void MeshCollider::unbind()
	{
		if (hasGeometry())
		{
			_mesh = {};
			_notifyEdition();
		}
	}

	const Geometry::Mesh &MeshCollider::mesh() const noexcept
	{
		return _mesh;
	}

	bool MeshCollider::hasGeometry() const noexcept
	{
		return _mesh.indexCount() != 0;
	}

	Geometry::AxisAlignedBox MeshCollider::_computeBoundingBox() const
	{
		if (!hasGeometry())
		{
			throw std::logic_error("An empty MeshCollider has no bounding box");
		}
		const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		return MeshContact::worldBounds(_mesh.bounds(), world);
	}

	void MeshCollider::_collectContactShapes(std::vector<ContactShape> &shapes) const
	{
		if (hasGeometry())
		{
			const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
			shapes.push_back({_participant(), boundingBox(), _mesh, world});
		}
	}
}
