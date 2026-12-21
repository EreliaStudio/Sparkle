#pragma once

#include <string>

#include "simulation/light/constants.hpp"
#include "simulation/light/contributor.hpp"
#include "simulation/light/frustum.hpp"

namespace spk::Light
{
	class Spot final : public Contributor
	{
	private:
		float _range = ::spk::Light::Constants::DefaultSpotRange;
		float _angle = ::spk::Light::Constants::DefaultSpotAngle;
		float _baseRadius = 0.0f;
		float _sphereCenterOffset = 0.0f;
		float _sphereRadius = 0.0f;

		void _updateLocalVolume(float range, float angle);

	public:
		explicit Spot(const std::string &name = "Spot light");

		[[nodiscard]] float range() const noexcept;
		void setRange(float range);
		// Half-angle in radians, strictly between 0 and pi/2.
		[[nodiscard]] float angle() const noexcept;
		void setAngle(float angle);

		[[nodiscard]] Vector3 worldPosition() const;
		// The local forward axis is -Z.
		[[nodiscard]] Vector3 worldDirection() const;
		[[nodiscard]] float baseRadius() const noexcept;
		[[nodiscard]] float boundingSphereRadius() const noexcept;
		[[nodiscard]] Vector3 boundingSphereCenter() const;
		[[nodiscard]] float angularAttenuation(const Vector3 &toReceiver) const;
		[[nodiscard]] float attenuation(float distance, const Vector3 &toReceiver) const;
		[[nodiscard]] bool intersects(const Frustum &frustum) const;
		[[nodiscard]] float priorityScore(
			const Frustum &frustum,
			const Vector3 &cameraPosition,
			float minLightDistance = ::spk::Light::Constants::DefaultMinDistance) const;
	};
}
