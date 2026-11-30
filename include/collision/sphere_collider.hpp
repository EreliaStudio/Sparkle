#pragma once

#include "collision/collider.hpp"

namespace spk
{
	class SphereCollider final : public Collider
	{
	private:
		double _radius = 0.5;

		[[nodiscard]] Shape _captureShape() const override
		{
			return Geometry::Sphere{{}, _radius};
		}

	public:
		explicit SphereCollider(const std::string &name = "Sphere collider") :
			Collider(name)
		{
		}

		[[nodiscard]] double radius() const noexcept
		{
			return _radius;
		}

		void setRadius(double radius)
		{
			_requirePositive(radius);
			_radius = radius;
			_notifyEdition();
		}
	};
}
