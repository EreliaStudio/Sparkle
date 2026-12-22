#pragma once

#include <string>

#include "engine/light/constants.hpp"
#include "engine/light/contributor.hpp"
#include "engine/light/frustum.hpp"

namespace spk::Light
{
	class Point final : public Contributor
	{
	private:
		float _range = ::spk::Light::Constants::DefaultPointRange;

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
			float minLightDistance = ::spk::Light::Constants::DefaultMinDistance) const;
	};
}
