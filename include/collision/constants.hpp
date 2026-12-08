#pragma once

#include <cstddef>

namespace spk::Collision
{
	struct Constants
	{
		// Physical contact band in world units: includes resting clearance and small depth.
		// Strict surface-intersection queries and trigger volumes do not use this band.
		static constexpr float ContactTolerance = 1e-4f;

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
	};
}
