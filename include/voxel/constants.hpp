#pragma once

#include <cstddef>

namespace spk::Voxel
{
	struct Constants
	{
		static constexpr float VoxelOcclusionTolerance = 1.0e-5f;
		static constexpr float OcclusionClipDenominatorTolerance = 1.0e-12f;
	};
}
