#pragma once

#include <cstddef>

namespace spk::Geometry
{
	struct Constants
	{
		// Spatial acceleration allocation and traversal policies.
		static constexpr std::size_t BVHBranchPackCapacity = 256;
		static constexpr std::size_t BVHTraversalStackCapacity = 64;
		static constexpr std::size_t MeshBVHDirectThreshold = 32;
		static constexpr std::size_t MeshBVHDefaultTrianglesPerLeaf = 8;
	};
}
