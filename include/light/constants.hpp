#pragma once

#include <cstddef>
#include <cstdint>

namespace spk::Light
{
	struct Constants
	{
		static constexpr std::uint32_t DefaultLightShadowResolution = 1024;
		static constexpr float DefaultPointLightRange = 10.0f;
		static constexpr float DefaultSpotLightRange = 10.0f;
		static constexpr float DefaultSpotLightAngle = 0.5235987756f;
		static constexpr float DefaultMinLightDistance = 0.01f;
		static constexpr std::size_t DirectionalShadowCascadeCount = 4;
		static constexpr double ShadowDirectionSquaredTolerance = 1.0e-12;
		static constexpr float ShadowUpFallbackThreshold = 0.95f;
		static constexpr float LocalShadowMaximumNearPlane = 0.05f;
		static constexpr float LocalShadowNearPlaneRangeFraction = 0.01f;
		static constexpr float DirectionalShadowMinimumRadius = 0.01f;
		static constexpr float DirectionalShadowMinimumPadding = 0.01f;
		static constexpr float DirectionalShadowPaddingFraction = 0.01f;
		static constexpr float DirectionalShadowMinimumNearPlane = 0.001f;
		static constexpr float DirectionalShadowExtentMargin = 0.54f;
		static constexpr float DirectionalShadowExtentQuantization = 64.0f;
		static constexpr std::size_t ShadowCacheMaximumBytes = 128u * 1024u * 1024u;
		static constexpr float LocalShadowDepthBias = 0.0005f;
		static constexpr float LocalShadowNormalBias = 0.025f;
		static constexpr float DirectionalShadowMinimumDepthBias = 0.000001f;
		static constexpr float DirectionalShadowDepthBiasTexelFactor = 0.35f;
	};
}
