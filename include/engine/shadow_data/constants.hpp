#pragma once

#include <cstddef>
#include <cstdint>

#include "engine/light/constants.hpp"

namespace spk::ShadowMap
{
	struct Constants
	{
		static constexpr std::uint32_t DefaultResolution = Light::Constants::DefaultShadowResolution;
		static constexpr std::size_t DirectionalCascadeCount = 4;
		static constexpr std::size_t MaxShadowSamplers = 16;
		static constexpr double DirectionSquaredTolerance = 1.0e-12;
		static constexpr float UpFallbackThreshold = 0.95f;
		static constexpr float LocalMaximumNearPlane = 0.05f;
		static constexpr float LocalNearPlaneRangeFraction = 0.01f;
		static constexpr float DirectionalMinimumRadius = 0.01f;
		static constexpr float DirectionalMinimumPadding = 0.01f;
		static constexpr float DirectionalPaddingFraction = 0.01f;
		static constexpr float DirectionalMinimumNearPlane = 0.001f;
		static constexpr float DirectionalExtentMargin = 0.54f;
		static constexpr float DirectionalExtentQuantization = 64.0f;
		static constexpr std::size_t CacheMaximumBytes = 128u * 1024u * 1024u;
		static constexpr float LocalDepthBias = 0.0005f;
		static constexpr float LocalNormalBias = 0.025f;
		static constexpr float DirectionalMinimumDepthBias = 0.000001f;
		static constexpr float DirectionalDepthBiasTexelFactor = 0.35f;
	};
}
