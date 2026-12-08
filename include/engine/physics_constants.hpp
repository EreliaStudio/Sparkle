#pragma once

#include <cstddef>

namespace spk::Physics
{
	struct Constants
	{
		static constexpr double MotionContactTolerance = 1e-8;
		// Mesh transforms/normals are stored as floats; include the exact angle limit.
		static constexpr double WalkableNormalTolerance = 1e-6;
		static constexpr double RigidParentRelativeTolerance = 1e-5;
		static constexpr std::size_t MaxMotionIterations = 32;
		static constexpr std::size_t MaxPenetrationIterations = 32;
		// Bound the cost of checking for additional externally attached shapes.
		static constexpr std::size_t MaxSupportValidationWatches = 4096;
	};
}
