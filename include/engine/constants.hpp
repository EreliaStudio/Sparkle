#pragma once

#include <cstddef>

namespace spk
{
	// Dependency-free configuration shared by the engine and its algorithms.
	// EngineHeadless::Constants exposes the same compile-time values.
	struct EngineConstants
	{
		// Physical policy: positive depth up to this world-unit value is contact.
		static constexpr float CollisionContactTolerance = 1e-4f;

		// Numerical tolerances: independent from the physical contact policy.
		static constexpr double GjkIntersectionRelativeTolerance = 1e-8;
		static constexpr double GjkDistanceTolerance = 1e-10;
		static constexpr double EpaConvergenceTolerance = 1e-7;
		static constexpr double EpaBarycentricTolerance = 1e-12;
		static constexpr double ShapeCastImpactTolerance = 1e-7;
		static constexpr double ShapeCastSafetyFraction = 0.5;
		static constexpr double TriangleIntersectionRelativeTolerance = 1e-10;
		static constexpr double TriangleBoxRelativeTolerance = 1e-12;
		static constexpr double TrianglePrimitiveRelativeTolerance = 1e-12;
		static constexpr double AffineDeterminantRelativeTolerance = 1e-12;

		// Bounded iterative algorithms.
		static constexpr int GjkIntersectionMaxIterations = 64;
		static constexpr int GjkDistanceMaxIterations = 128;
		static constexpr int EpaMaxIterations = 128;
		static constexpr int LinearShapeCastMaxIterations = 128;
		static constexpr int AngularShapeCastMaxIterations = 512;
		static constexpr int CapsuleTriangleBisectionMaxIterations = 64;

		// Allocation tuning; capacities are not hard limits.
		static constexpr std::size_t EpaInitialSampleCapacity = 64;
		static constexpr std::size_t EpaInitialVertexCapacity = 4 + EpaMaxIterations;
		static constexpr std::size_t EpaInitialFaceCapacity = 4 + 2 * EpaMaxIterations;
		static constexpr std::size_t BVHBranchPackCapacity = 256;
		static constexpr std::size_t BVHTraversalStackCapacity = 64;
		static constexpr std::size_t MeshBVHDirectThreshold = 32;
		static constexpr std::size_t MeshBVHDefaultTrianglesPerLeaf = 8;

		// Rendering defaults.
		static constexpr float DefaultViewExposure = 1.0f;
		static constexpr float DefaultViewTargetFPS = 60.0f;
	};
}
