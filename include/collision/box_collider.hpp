#pragma once

#include "collision/collider.hpp"

namespace spk
{
	class BoxCollider final : public Collider
	{
	private:
		Geometry::Vector _halfExtents{0.5, 0.5, 0.5};

		[[nodiscard]] Shape _captureShape() const override
		{
			return Geometry::AxisAlignedBox{-_halfExtents, _halfExtents};
		}

	public:
		explicit BoxCollider(const std::string &name = "Box collider") :
			Collider(name)
		{
		}

		[[nodiscard]] const Geometry::Vector &halfExtents() const noexcept
		{
			return _halfExtents;
		}

		void setHalfExtents(const Geometry::Vector &halfExtents)
		{
			_requirePositive(halfExtents.x);
			_requirePositive(halfExtents.y);
			_requirePositive(halfExtents.z);
			_halfExtents = halfExtents;
			_notifyEdition();
		}
	};
}
