#include "collision/sphere_collider.hpp"

#include "primitive_bounds.hpp"

#include <cmath>
#include <stdexcept>

namespace spk
{
	SphereCollider::SphereCollider(const std::string &name) :
		Collider(name)
	{
	}

	const Vector3 &SphereCollider::center() const noexcept
	{
		return _center;
	}

	void SphereCollider::setCenter(const Vector3 &center)
	{
		if (!PrimitiveBounds::finite(center))
		{
			throw std::invalid_argument("SphereCollider requires a finite center");
		}
		if (_center == center)
		{
			return;
		}
		_center = center;
		_notifyEdition();
	}

	float SphereCollider::radius() const noexcept
	{
		return _radius;
	}

	void SphereCollider::setRadius(float radius)
	{
		if (!std::isfinite(radius) || radius < 0.0f)
		{
			throw std::invalid_argument("SphereCollider requires finite, nonnegative radius");
		}
		if (_radius == radius)
		{
			return;
		}
		_radius = radius;
		_notifyEdition();
	}

	Geometry::AxisAlignedBox SphereCollider::_computeBoundingBox() const
	{
		const auto matrix = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		return PrimitiveBounds::worldBounds(matrix, _center, [&](std::size_t row) {
			return _radius * std::hypot(static_cast<double>(matrix[0][row]), static_cast<double>(matrix[1][row]), static_cast<double>(matrix[2][row]));
		});
	}
}
