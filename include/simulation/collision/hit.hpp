#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "simulation/collision/constants.hpp"
#include "simulation/collision/shape_cast.hpp"

namespace spk
{
	class Collider;

	// IDs and names are snapshots, valid even after an element is detached.
	// Collider pointers are borrowed: callback recipients must not retain them.
	// Query results remain usable only while the referenced colliders live.
	// A destroyed callback participant has a null collider pointer.
	struct CollisionParticipant
	{
		const Collider *collider = nullptr;
		std::uint64_t colliderId = 0;
		std::uint64_t elementId = 0;
		std::string elementName;
		std::size_t geometryIndex = 0;
	};

	struct CollisionHit
	{
		CollisionParticipant self;
		CollisionParticipant other;
		std::optional<ShapeCasting::Point> normal{};
		std::optional<double> penetrationDepth{};
		bool surfaceOnly = false;
	};

}
