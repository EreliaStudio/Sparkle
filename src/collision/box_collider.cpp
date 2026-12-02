#include "collision/box_collider.hpp"

#include "primitive_bounds.hpp"

#include <cmath>
#include <stdexcept>

namespace spk
{
	BoxCollider::BoxCollider(const std::string &name) :
		Collider(name)
	{
	}

	const Vector3 &BoxCollider::center() const noexcept
	{
		return _center;
	}

	void BoxCollider::setCenter(const Vector3 &center)
	{
		if (!PrimitiveBounds::finite(center))
		{
			throw std::invalid_argument("BoxCollider requires a finite center");
		}
		if (_center == center)
		{
			return;
		}
		_center = center;
		_notifyEdition();
	}

	const Vector3 &BoxCollider::size() const noexcept
	{
		return _size;
	}

	void BoxCollider::setSize(const Vector3 &size)
	{
		if (!PrimitiveBounds::finite(size) || size.x < 0.0f || size.y < 0.0f || size.z < 0.0f)
		{
			throw std::invalid_argument("BoxCollider requires finite, nonnegative size");
		}
		if (_size == size)
		{
			return;
		}
		_size = size;
		_notifyEdition();
	}

	void BoxCollider::_collectContactShapes(std::vector<ContactShape> &shapes) const
	{
		const auto matrix = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		shapes.push_back({_participant(), boundingBox(), CollisionGeometry::Box{_center, _size}, matrix});
	}

	Geometry::AxisAlignedBox BoxCollider::_computeBoundingBox() const
	{
		const auto matrix = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		return PrimitiveBounds::box(matrix, _center, _size);
	}
}
