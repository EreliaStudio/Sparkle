#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace spk
{
	// Mathematical constants and numerical policies, independent of the engine.
	struct Constants
	{
		static constexpr float Pi = std::numbers::pi_v<float>;
		static constexpr float DegreesPerHalfTurn = 180.0f;
		static constexpr float DegreesPerFullTurn = 2 * DegreesPerHalfTurn;
		static constexpr float DegreesPerQuarterTurn = DegreesPerHalfTurn / 2;

		static constexpr float QuaternionGimbalLockThreshold = 1.0f - 1.0e-6f;
		static constexpr float QuaternionSlerpLinearThreshold = 0.9995f;
		static constexpr float QuaternionLookAtParallelTolerance = 0.000001f;
		static constexpr float QuaternionLookAtFallbackThreshold = 0.999f;

		static constexpr int PerlinDefaultOctaves = 3;
		static constexpr int PerlinMaxOctaves = 32;
		static constexpr float PerlinDefaultPersistence = 0.5f;
		static constexpr float PerlinDefaultLacunarity = 2.0f;
		static constexpr float PerlinDefaultFrequency = 1.0f;
		static constexpr std::size_t PerlinLatticePeriod = 256;
		static constexpr std::uint32_t PerlinLatticeMask = PerlinLatticePeriod - 1;
		static constexpr float PerlinLatticeCoordinateLimit = 0x1p31f;

		static constexpr std::uint64_t SplitMix64Increment = 0x9E3779B97F4A7C15ULL;
		static constexpr std::uint64_t SplitMix64Multiplier1 = 0xBF58476D1CE4E5B9ULL;
		static constexpr std::uint64_t SplitMix64Multiplier2 = 0x94D049BB133111EBULL;
		static constexpr int SplitMix64Shift1 = 30;
		static constexpr int SplitMix64Shift2 = 27;
		static constexpr int SplitMix64Shift3 = 31;
		static constexpr int SplitMix64UpperWordShift = 32;
		static constexpr std::uint32_t DomainWarpYSeedSalt = 0x9e3779b9u;
		static constexpr std::uint32_t DomainWarpZSeedSalt = 0x85ebca6bu;

		// Fixed algorithm tables, retained verbatim for deterministic noise.
		static constexpr std::array<std::array<float, 2>, 16> PerlinGradients2D{{{1.000000000f, 0.0f}, {0.923879533f, 0.382683432f}, {0.707106781f, 0.707106781f}, {0.382683432f, 0.923879533f}, {0.0f, 1.000000000f}, {-0.382683432f, 0.923879533f}, {-0.707106781f, 0.707106781f}, {-0.923879533f, 0.382683432f}, {-1.000000000f, 0.0f}, {-0.923879533f, -0.382683432f}, {-0.707106781f, -0.707106781f}, {-0.382683432f, -0.923879533f}, {0.0f, -1.000000000f}, {0.382683432f, -0.923879533f}, {0.707106781f, -0.707106781f}, {0.923879533f, -0.382683432f}}};
		static constexpr std::array<std::array<float, 3>, 32> PerlinGradients3D{{{0.0f, -0.894427191f, -0.447213595f}, {0.0f, -0.894427191f, 0.447213595f}, {0.0f, 0.894427191f, -0.447213595f}, {0.0f, 0.894427191f, 0.447213595f}, {0.0f, -0.447213595f, -0.894427191f}, {0.0f, -0.447213595f, 0.894427191f}, {0.0f, 0.447213595f, -0.894427191f}, {0.0f, 0.447213595f, 0.894427191f}, {-0.447213595f, 0.0f, -0.894427191f}, {0.447213595f, 0.0f, -0.894427191f}, {-0.447213595f, 0.0f, 0.894427191f}, {0.447213595f, 0.0f, 0.894427191f}, {-0.894427191f, 0.0f, -0.447213595f}, {0.894427191f, 0.0f, -0.447213595f}, {-0.894427191f, 0.0f, 0.447213595f}, {0.894427191f, 0.0f, 0.447213595f}, {-0.894427191f, -0.447213595f, 0.0f}, {-0.894427191f, 0.447213595f, 0.0f}, {0.894427191f, -0.447213595f, 0.0f}, {0.894427191f, 0.447213595f, 0.0f}, {-0.447213595f, -0.894427191f, 0.0f}, {-0.447213595f, 0.894427191f, 0.0f}, {0.447213595f, -0.894427191f, 0.0f}, {0.447213595f, 0.894427191f, 0.0f}, {-0.577350269f, -0.577350269f, -0.577350269f}, {-0.577350269f, -0.577350269f, 0.577350269f}, {-0.577350269f, 0.577350269f, -0.577350269f}, {-0.577350269f, 0.577350269f, 0.577350269f}, {0.577350269f, -0.577350269f, -0.577350269f}, {0.577350269f, -0.577350269f, 0.577350269f}, {0.577350269f, 0.577350269f, -0.577350269f}, {0.577350269f, 0.577350269f, 0.577350269f}}};
	};
}
