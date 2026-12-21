#pragma once

#include "simulation/collision/hit.hpp"

namespace spk
{
	class CollisionContactTracker
	{
	protected:
		CollisionContactTracker() = default;

	public:
		virtual ~CollisionContactTracker() = default;
		CollisionContactTracker(const CollisionContactTracker &) = delete;
		CollisionContactTracker &operator=(const CollisionContactTracker &) = delete;

		virtual void track(const CollisionHit &hit, bool entering) = 0;
	};
}
