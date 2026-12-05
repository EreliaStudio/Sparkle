#include "collision/chunk_collider.hpp"

#include "mesh_contact.hpp"

#include <stdexcept>
#include <utility>

namespace spk
{
	ChunkCollider::ChunkCollider(const std::string &name) :
		Collider(name)
	{
	}

	void ChunkCollider::bind(Geometry::Mesh mesh)
	{
		_mesh = mesh.indexCount() == 0 ? Geometry::Mesh{} : MeshContact::prepare(std::move(mesh));
		_notifyEdition();
	}

	void ChunkCollider::bind(Geometry::MeshBVH mesh)
	{
		_mesh = MeshContact::prepare(std::move(mesh));
		_notifyEdition();
	}

	void ChunkCollider::unbind()
	{
		if (hasGeometry())
		{
			_mesh = {};
			_notifyEdition();
		}
	}

	bool ChunkCollider::hasGeometry() const noexcept
	{
		return _mesh.indexCount() != 0;
	}

	Geometry::AxisAlignedBox ChunkCollider::_computeBoundingBox() const
	{
		if (!hasGeometry())
		{
			throw std::logic_error("An empty ChunkCollider has no bounding box");
		}
		const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		return MeshContact::worldBounds(_mesh.bounds(), world);
	}

	void ChunkCollider::_collectContactShapes(std::vector<ContactShape> &shapes) const
	{
		if (hasGeometry())
		{
			const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
			shapes.push_back({_participant(), boundingBox(), _mesh, world});
		}
	}
}
