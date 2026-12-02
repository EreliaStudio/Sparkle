#include "collision/capsule_collider.hpp"

#include "primitive_bounds.hpp"

#include <cmath>
#include <stdexcept>

namespace spk
{
	CapsuleCollider::CapsuleCollider(const std::string &name) :
		Collider(name)
	{
	}

	const Vector3 &CapsuleCollider::center() const noexcept
	{
		return _center;
	}

	void CapsuleCollider::setCenter(const Vector3 &center)
	{
		if (!PrimitiveBounds::finite(center))
		{
			throw std::invalid_argument("CapsuleCollider requires a finite center");
		}
		if (_center == center)
		{
			return;
		}
		_center = center;
		_notifyEdition();
	}

	float CapsuleCollider::radius() const noexcept
	{
		return _radius;
	}

	void CapsuleCollider::setRadius(float radius)
	{
		if (!std::isfinite(radius) || radius < 0.0f)
		{
			throw std::invalid_argument("CapsuleCollider requires finite, nonnegative radius");
		}
		if (_radius == radius)
		{
			return;
		}
		_radius = radius;
		_notifyEdition();
	}

	float CapsuleCollider::halfSegmentLength() const noexcept
	{
		return _halfSegmentLength;
	}

	void CapsuleCollider::setHalfSegmentLength(float halfSegmentLength)
	{
		if (!std::isfinite(halfSegmentLength) || halfSegmentLength < 0.0f)
		{
			throw std::invalid_argument("CapsuleCollider requires finite, nonnegative halfSegmentLength");
		}
		if (_halfSegmentLength == halfSegmentLength)
		{
			return;
		}
		_halfSegmentLength = halfSegmentLength;
		_notifyEdition();
	}

	void CapsuleCollider::_collectContactShapes(std::vector<ContactShape> &shapes) const
	{
		const auto matrix = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		shapes.push_back({_participant(), boundingBox(), CollisionGeometry::Capsule{_center, _radius, _halfSegmentLength}, matrix});
	}

	Geometry::AxisAlignedBox CapsuleCollider::_computeBoundingBox() const
	{
		const auto matrix = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		return PrimitiveBounds::capsule(matrix, _center, _radius, _halfSegmentLength);
	}
}
