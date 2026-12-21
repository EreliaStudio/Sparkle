#pragma once

#include <cstdint>

namespace spk::Light
{
	struct Constants
	{
		static constexpr std::uint32_t DefaultShadowResolution = 1024;
		static constexpr float DefaultPointRange = 10.0f;
		static constexpr float DefaultSpotRange = 10.0f;
		static constexpr float DefaultSpotAngle = 0.5235987756f;
		static constexpr float DefaultMinDistance = 0.01f;
	};
}
