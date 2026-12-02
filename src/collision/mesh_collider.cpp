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

	void MeshCollider::bind(Geometry::MeshBVH mesh)
	{
		_mesh = std::move(mesh);
		_notifyEdition();
	}

	void MeshCollider::unbind()
	{
		if (_mesh)
		{
			_mesh.reset();
			_notifyEdition();
		}
	}

	bool MeshCollider::hasGeometry() const noexcept
	{
		return _mesh && _mesh->triangleCount() != 0;
	}

	Geometry::AxisAlignedBox MeshCollider::_computeBoundingBox() const
	{
		if (!hasGeometry())
		{
			throw std::logic_error("An empty MeshCollider has no bounding box");
		}
		const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		return MeshContact::worldBounds(_mesh->boundingBox(), world);
	}

	void MeshCollider::_collectContactShapes(std::vector<ContactShape> &shapes) const
	{
		if (hasGeometry())
		{
			const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
			shapes.push_back({_participant(), boundingBox(), *_mesh, world});
		}
	}
}
