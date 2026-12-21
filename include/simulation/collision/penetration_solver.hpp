#pragma once

#include <optional>

#include "simulation/collision/hit.hpp"

namespace spk::Collision
{
	// Pure world-space position correction. The contact must describe the
	// current geometry; its normal points from other towards self.
	class PenetrationSolver final
	{
	public:
		struct Correction
		{
			ShapeCasting::Point self{};
			ShapeCasting::Point other{};
		};

		[[nodiscard]] static std::optional<Correction> solve(const CollisionHit &hit, bool selfMovable, bool otherMovable);
	};
}
