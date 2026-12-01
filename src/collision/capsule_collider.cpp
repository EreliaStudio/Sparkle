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

	Geometry::AxisAlignedBox CapsuleCollider::_computeBoundingBox() const
	{
		const auto matrix = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		return PrimitiveBounds::worldBounds(matrix, _center, [&](std::size_t row) {
			return _radius * std::hypot(static_cast<double>(matrix[0][row]), static_cast<double>(matrix[1][row]), static_cast<double>(matrix[2][row])) +
				   _halfSegmentLength * std::abs(static_cast<double>(matrix[1][row]));
		});
	}
}
