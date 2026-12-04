#pragma once

#include <string>

#include "light/constants.hpp"
#include "light/contributor.hpp"
#include "light/frustum.hpp"

namespace spk::Light
{
	class Point final : public Contributor
	{
	private:
		float _range = ::spk::Light::Constants::DefaultPointLightRange;

	public:
		explicit Point(const std::string &name = "Point light");

		[[nodiscard]] float range() const noexcept;
		void setRange(float range);
		[[nodiscard]] Vector3 worldPosition() const;
		[[nodiscard]] float attenuation(float distance) const;
		[[nodiscard]] bool intersects(const Frustum &frustum) const;
		[[nodiscard]] float priorityScore(
			const Frustum &frustum,
			const Vector3 &cameraPosition,
			float minLightDistance = ::spk::Light::Constants::DefaultMinLightDistance) const;
	};
}
