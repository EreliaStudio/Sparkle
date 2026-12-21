#pragma once

#include "simulation/voxel/constants.hpp"
#include "simulation/voxel/definition.hpp"
#include "simulation/voxel/occlusion/result.hpp"

namespace spk::Voxel::Occlusion
{
	class Algorithm final
	{
	public:
		[[nodiscard]] static Result compute(
			const Definition &source,
			Shape::Orientation sourceOrientation,
			const Definition &blocker,
			Shape::Orientation blockerOrientation,
			Shape::Face direction,
			float tolerance = ::spk::Voxel::Constants::OcclusionTolerance);
	};
}
