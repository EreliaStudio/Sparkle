#pragma once

#include "collision/collider.hpp"

namespace spk
{
	class CapsuleCollider : public Collider
	{
	private:
		Vector3 _center{};
		float _radius = 0.5f;
		float _halfSegmentLength = 0.5f;

	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override;
		void _collectContactShapes(std::vector<ContactShape> &shapes) const override;

	public:
		explicit CapsuleCollider(const std::string &name = "Capsule collider");

		[[nodiscard]] const Vector3 &center() const noexcept;
		void setCenter(const Vector3 &center);

		[[nodiscard]] float radius() const noexcept;
		void setRadius(float radius);

		[[nodiscard]] float halfSegmentLength() const noexcept;
		void setHalfSegmentLength(float halfSegmentLength);
	};
}
