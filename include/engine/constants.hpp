#pragma once

namespace spk
{
	// Dependency-free configuration shared by the engine and its algorithms.
	// EngineHeadless::Constants exposes the same compile-time values.
	struct EngineConstants
	{
		// Rendering defaults.
		static constexpr float DefaultViewExposure = 1.0f;
		static constexpr float DefaultViewTargetFPS = 60.0f;
	};
}
