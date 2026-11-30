#pragma once

#include "collision/collider.hpp"

namespace spk
{
	class CapsuleCollider final : public Collider
	{
	private:
		double _radius = 0.3;
		double _height = 1.8;

		[[nodiscard]] Shape _captureShape() const override
		{
			const double halfSpine = _height * 0.5 - _radius;
			return Geometry::Capsule{{{0.0, -halfSpine, 0.0}, {0.0, halfSpine, 0.0}}, _radius};
		}

	public:
		explicit CapsuleCollider(const std::string &name = "Capsule collider") :
			Collider(name)
		{
		}

		[[nodiscard]] double radius() const noexcept
		{
			return _radius;
		}

		[[nodiscard]] double height() const noexcept
		{
			return _height;
		}

		void setDimensions(double radius, double height)
		{
			_requirePositive(radius);
			_requirePositive(height);
			if (radius > height * 0.5)
			{
				throw Exception("Capsule height must be at least twice its radius");
			}
			_radius = radius;
			_height = height;
			_notifyEdition();
		}
	};
}
