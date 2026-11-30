#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "geometry/intersection.hpp"

namespace spk::Geometry
{
	struct OrientedBox
	{
		Vector center;
		Vector halfExtents;
		std::array<Vector, 3> axis{Vector{1, 0, 0}, Vector{0, 1, 0}, Vector{0, 0, 1}};
	};

	struct Contact
	{
		enum class Status
		{
			Separated,
			Touching,
			Penetrating,
			InvalidInput,
			Indeterminate,
			Unsupported,
			Filtered
		};

		Status status = Status::Indeterminate;
		double penetration = 0.0;
		Vector normal{}; // From the second shape toward the first.
		Vector firstPoint{};
		Vector secondPoint{};
		bool penetrationValid = false;
		bool normalValid = false;
		bool witnessValid = false;
		bool complete = true;
		std::optional<std::size_t> firstFeature;
		std::optional<std::size_t> secondFeature;
		double separation = 0.0;
		bool separationValid = false;

		[[nodiscard]] bool overlaps() const noexcept
		{
			return status == Status::Touching || status == Status::Penetrating;
		}

		[[nodiscard]] Contact reversed() const noexcept;
	};

	namespace ContactAlgorithm
	{
		[[nodiscard]] Contact overlap(const Sphere &first, const Sphere &second);
		[[nodiscard]] Contact overlap(const Sphere &first, const Capsule &second);
		[[nodiscard]] Contact overlap(const Capsule &first, const Sphere &second);
		[[nodiscard]] Contact overlap(const Capsule &first, const Capsule &second);
		[[nodiscard]] Contact overlap(const Sphere &first, const OrientedBox &second);
		[[nodiscard]] Contact overlap(const OrientedBox &first, const Sphere &second);
		[[nodiscard]] Contact overlap(const Capsule &first, const OrientedBox &second);
		[[nodiscard]] Contact overlap(const OrientedBox &first, const Capsule &second);
		[[nodiscard]] Contact overlap(const OrientedBox &first, const OrientedBox &second);
		[[nodiscard]] Contact overlap(const Sphere &first, const Triangle &second);
		[[nodiscard]] Contact overlap(const Capsule &first, const Triangle &second);
		[[nodiscard]] Contact overlap(const OrientedBox &first, const Triangle &second);
		[[nodiscard]] Contact overlap(const Triangle &first, const Sphere &second);
		[[nodiscard]] Contact overlap(const Triangle &first, const Capsule &second);
		[[nodiscard]] Contact overlap(const Triangle &first, const OrientedBox &second);
	}
}
