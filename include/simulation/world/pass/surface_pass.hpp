#pragma once
#include "simulation/world/generator.hpp"
namespace spk::World
{
	template <typename TChunk, typename TGenerationData>
	using SurfacePass = typename Generator<TChunk, TGenerationData>::ColumnPass;
}
