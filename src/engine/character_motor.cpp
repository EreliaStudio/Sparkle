#include "motion/character_motor.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "geometry/bounds.hpp"

namespace spk
{
	namespace
	{
		using Vector = Geometry::Vector;
		using Capsule = Geometry::Capsule;
		using Motor = CharacterMotor;
		using Status = Motor::Status;

		[[nodiscard]] Vector multiply(const Vector &value, double scalar)
		{
			return value * Vector{scalar, scalar, scalar};
		}

		[[nodiscard]] double magnitude(const Vector &value)
		{
			return std::hypot(value.x, value.y, value.z);
		}

		[[nodiscard]] Capsule translate(const Capsule &capsule, const Vector &delta)
		{
			return {{capsule.spine.start + delta, capsule.spine.end + delta}, capsule.radius};
		}

		[[nodiscard]] Status statusOf(CollisionSystem::Status status)
		{
			if (status == CollisionSystem::Status::Complete)
			{
				return Status::Complete;
			}
			return status == CollisionSystem::Status::IncompleteCoverage ? Status::IncompleteCoverage : Status::Indeterminate;
		}

		[[nodiscard]] bool valid(const Motor::Config &config)
		{
			return std::isfinite(config.gravity) && config.gravity >= 0.0 && std::isfinite(config.jumpSpeed) && config.jumpSpeed >= 0.0 && std::isfinite(config.stepHeight) && config.stepHeight >= 0.0 && std::isfinite(config.groundSnap) && config.groundSnap >= 0.0 && std::isfinite(config.minimumGroundNormalY) && config.minimumGroundNormalY > 0.0 && config.minimumGroundNormalY <= 1.0 && std::isfinite(config.skin) && config.skin > 0.0 && std::isfinite(config.maximumRecovery) && config.maximumRecovery >= 0.0 && config.slideIterations > 0 && config.slideIterations <= 32;
		}

		struct Sweep
		{
			Status status = Status::Complete;
			Vector displacement{};
			std::vector<Vector> normals;
			bool blocked = false;
		};

		[[nodiscard]] Sweep sweep(
			const CollisionSystem::View &scene,
			const Capsule &capsule,
			const Vector &desired,
			const Motor::Config &config,
			const CollisionSystem::Filter &filter,
			bool slide,
			bool constrainSlope)
		{
			Sweep result;
			Vector remaining = desired;
			for (std::size_t iteration = 0; iteration < config.slideIterations; ++iteration)
			{
				const double length = magnitude(remaining);
				if (!std::isfinite(length))
				{
					result.status = Status::InvalidInput;
					return result;
				}
				if (length <= 1e-12)
				{
					return result;
				}
				const auto cast = scene.cast(translate(capsule, result.displacement), remaining, filter);
				result.status = statusOf(cast.status);
				if (result.status != Status::Complete)
				{
					return result;
				}
				if (cast.hitContainer.empty())
				{
					result.displacement += remaining;
					return result;
				}
				result.blocked = true;
				const double advance = std::clamp(cast.safeFraction - config.skin / length, 0.0, 1.0);
				result.displacement += multiply(remaining, advance);
				remaining = multiply(remaining, 1.0 - advance);
				for (const auto &hit : cast.hitContainer)
				{
					if (hit.cast.safeFraction > cast.safeFraction + 1e-7)
					{
						break;
					}
					if (hit.cast.status == Geometry::ShapeCast::Status::InitialOverlap)
					{
						result.status = Status::InitialOverlap;
						return result;
					}
					if (!hit.cast.contact.normalValid)
					{
						result.status = Status::Indeterminate;
						return result;
					}
					result.normals.push_back(hit.cast.contact.normal);
				}
				if (!slide)
				{
					return result;
				}

				// Project against all accumulated constraints, not just the
				// most recent triangle. An unresolved corner stops safely.
				const auto before = remaining;
				for (std::size_t pass = 0; pass <= result.normals.size(); ++pass)
				{
					for (auto normal : result.normals)
					{
						if (constrainSlope && normal.y > 0.0 && normal.y < config.minimumGroundNormalY)
						{
							normal.y = 0.0;
							const double planarLength = magnitude(normal);
							if (planarLength == 0.0)
							{
								continue;
							}
							normal = multiply(normal, 1.0 / planarLength);
						}
						const double inward = remaining.dot(normal);
						if (inward < 0.0)
						{
							remaining -= multiply(normal, inward);
						}
					}
				}
				bool feasible = true;
				for (const auto &normal : result.normals)
				{
					feasible = feasible && remaining.dot(normal) >= -1e-10;
				}
				if (!feasible || (advance == 0.0 && magnitude(before - remaining) <= 1e-12))
				{
					return result;
				}
			}
			result.blocked = true;
			return result;
		}

		[[nodiscard]] bool ground(const Sweep &sweep, const Motor::Config &config)
		{
			return std::any_of(sweep.normals.begin(), sweep.normals.end(), [&](const Vector &normal) {
				return normal.y >= config.minimumGroundNormalY;
			});
		}
	}

	CharacterMotor::Status CharacterMotor::validatePose(const CollisionSystem::View &scene, const Geometry::Capsule &capsule, CollisionSystem::Filter filter)
	{
		if (!Geometry::BoundsAlgorithm::bounds(capsule))
		{
			return Status::InvalidInput;
		}
		filter.triggers = false;
		filter.queryOnly = false;
		const auto overlaps = scene.overlap(capsule, filter);
		const auto status = statusOf(overlaps.status);
		if (status != Status::Complete)
		{
			return status;
		}
		for (const auto &hit : overlaps.hitContainer)
		{
			if (hit.contact.status == Geometry::Contact::Status::Penetrating)
			{
				return Status::InitialOverlap;
			}
		}
		if (!scene.certifiesExterior(capsule.spine.start) || !scene.certifiesExterior(capsule.spine.end))
		{
			return Status::Indeterminate;
		}
		return Status::Complete;
	}

	CharacterMotor::Result CharacterMotor::step(
		const CollisionSystem::View &scene,
		const Geometry::Capsule &capsule,
		const Config &config,
		const Intent &intent,
		const State &state,
		double fixedDeltaSeconds,
		CollisionSystem::Filter filter)
	{
		const auto spine = capsule.spine.end - capsule.spine.start;
		if (!valid(config) || !Geometry::BoundsAlgorithm::bounds(capsule) || !Geometry::BoundsAlgorithm::finite(intent.planarVelocity) || !std::isfinite(state.verticalVelocity) || !std::isfinite(fixedDeltaSeconds) || fixedDeltaSeconds <= 0.0 || std::abs(spine.x) > 1e-8 || std::abs(spine.z) > 1e-8 || config.skin >= capsule.radius)
		{
			return {Status::InvalidInput, {}, state};
		}
		filter.triggers = false;
		filter.queryOnly = false;
		const auto initial = validatePose(scene, capsule, filter);

		if (initial == Status::InitialOverlap && config.maximumRecovery > 0.0 && scene.certifiesExterior(capsule.spine.start) && scene.certifiesExterior(capsule.spine.end))
		{
			// Only recover from one convex target with a reliable separating
			// translation. Never guess a direction for an embedded mesh or
			// for several competing penetrations.
			const auto overlaps = scene.overlap(capsule, filter);
			const CollisionSystem::OverlapHit *penetration = nullptr;
			for (const auto &hit : overlaps.hitContainer)
			{
				if (hit.contact.status != Geometry::Contact::Status::Penetrating)
				{
					continue;
				}
				if (penetration != nullptr)
				{
					return {initial, {}, state};
				}
				penetration = &hit;
			}
			if (penetration != nullptr && scene.region(penetration->collider) && penetration->contact.normalValid && penetration->contact.penetrationValid)
			{
				const double distance = penetration->contact.penetration + config.skin;
				if (distance <= std::min(config.maximumRecovery, capsule.radius * 0.5))
				{
					const auto correction = multiply(penetration->contact.normal, distance);
					auto recoveryFilter = filter;
					recoveryFilter.ignoredCollider = penetration->collider;
					const auto cast = scene.cast(capsule, correction, recoveryFilter);
					if (cast.status == CollisionSystem::Status::Complete && cast.hitContainer.empty() && validatePose(scene, translate(capsule, correction), filter) == Status::Complete)
					{
						Result recovered{Status::Complete, correction, {}};
						recovered.recovered = true;
						return recovered;
					}
				}
			}
		}
		if (initial != Status::Complete)
		{
			return {initial, {}, state};
		}

		Result result{Status::Complete, {}, state};
		const bool jumping = state.grounded && intent.jump;
		result.state.grounded = false;
		result.state.verticalVelocity = (jumping ? config.jumpSpeed : (state.grounded ? 0.0 : state.verticalVelocity)) - config.gravity * fixedDeltaSeconds;
		const Vector planar{intent.planarVelocity.x * fixedDeltaSeconds, 0.0, intent.planarVelocity.z * fixedDeltaSeconds};
		const auto walking = sweep(scene, capsule, planar, config, filter, true, true);
		if (walking.status != Status::Complete)
		{
			return {walking.status, {}, state};
		}
		result.displacement = walking.displacement;
		result.blocked = walking.blocked;

		// Three independently swept legs. A failed trial never changes the
		// baseline path; only a verified walkable landing accepts a step.
		if (state.grounded && !jumping && walking.blocked && config.stepHeight > 0.0 && magnitude(planar) > 0.0)
		{
			const Vector up{0.0, config.stepHeight, 0.0};
			const auto raised = sweep(scene, capsule, up, config, filter, false, false);
			if (raised.status == Status::Complete && !raised.blocked)
			{
				const auto across = sweep(scene, translate(capsule, raised.displacement), planar, config, filter, false, true);
				if (across.status == Status::Complete && !across.blocked)
				{
					const auto offset = raised.displacement + across.displacement;
					const auto down = sweep(scene, translate(capsule, offset), {0.0, -config.stepHeight - config.groundSnap, 0.0}, config, filter, false, false);
					if (down.status == Status::Complete && ground(down, config))
					{
						const auto candidate = offset + down.displacement;
						if (candidate.y <= config.stepHeight && candidate.y >= -config.groundSnap && validatePose(scene, translate(capsule, candidate), filter) == Status::Complete)
						{
							result.displacement = candidate;
							result.stepped = true;
							result.blocked = false;
						}
					}
				}
			}
		}

		const auto vertical = sweep(scene, translate(capsule, result.displacement), {0.0, result.state.verticalVelocity * fixedDeltaSeconds, 0.0}, config, filter, false, false);
		if (vertical.status != Status::Complete)
		{
			return {vertical.status, {}, state};
		}
		result.displacement += vertical.displacement;
		if (vertical.blocked)
		{
			result.state.grounded = result.state.verticalVelocity <= 0.0 && ground(vertical, config);
			result.state.verticalVelocity = 0.0;
		}
		if (!jumping && result.state.verticalVelocity <= 0.0 && config.groundSnap > 0.0)
		{
			const auto snap = sweep(scene, translate(capsule, result.displacement), {0.0, -config.groundSnap, 0.0}, config, filter, false, false);
			if (snap.status == Status::Complete && ground(snap, config))
			{
				result.displacement += snap.displacement;
				result.state.grounded = true;
				result.state.verticalVelocity = 0.0;
			}
		}
		const auto finalStatus = validatePose(scene, translate(capsule, result.displacement), filter);
		if (finalStatus != Status::Complete)
		{
			return {finalStatus, {}, state};
		}
		return result;
	}
}
