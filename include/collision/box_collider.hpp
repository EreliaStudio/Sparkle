#pragma once

#include "collision/collider.hpp"

namespace spk
{
	class BoxCollider : public Collider
	{
	private:
		Vector3 _center{};
		Vector3 _size{1.0f, 1.0f, 1.0f};

	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override;
		void _collectContactShapes(std::vector<ContactShape> &shapes) const override;

	public:
		explicit BoxCollider(const std::string &name = "Box collider");

		[[nodiscard]] const Vector3 &center() const noexcept;
		void setCenter(const Vector3 &center);

		[[nodiscard]] const Vector3 &size() const noexcept;
		void setSize(const Vector3 &size);
	};
}
