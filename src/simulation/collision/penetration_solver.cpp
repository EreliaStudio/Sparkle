#include "simulation/collision/penetration_solver.hpp"

#include <cmath>

#include "simulation/collision/constants.hpp"

namespace spk::Collision
{
	std::optional<PenetrationSolver::Correction> PenetrationSolver::solve(const CollisionHit &hit, bool selfMovable, bool otherMovable)
	{
		if ((!selfMovable && !otherMovable) || hit.surfaceOnly || !hit.normal || !hit.penetrationDepth || !std::isfinite(*hit.penetrationDepth) || *hit.penetrationDepth <= Constants::ContactTolerance)
		{
			return std::nullopt;
		}
		const auto &normal = *hit.normal;
		const double length = std::hypot(normal.x, normal.y, normal.z);
		if (!std::isfinite(length) || length <= 0)
		{
			return std::nullopt;
		}
		const auto direction = normal / ShapeCasting::Point{length, length, length};
		const double depth = *hit.penetrationDepth / (static_cast<int>(selfMovable) + static_cast<int>(otherMovable));
		const auto displacement = direction * ShapeCasting::Point{depth, depth, depth};
		return Correction{selfMovable ? displacement : ShapeCasting::Point{}, otherMovable ? -displacement : ShapeCasting::Point{}};
	}
}
