#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/container/named_mask.hpp"
#include "core/base/contract_provider.hpp"
#include "engine/collision/contact_tracker.hpp"
#include "engine/collision/hit.hpp"
#include "engine/ecs3d/component3d.hpp"
#include "engine/ecs/system.hpp"

namespace spk
{
	class Collider;
	class PhysicsComponent3D;

	class PhysicsSystem3D final : public System,
								  public CollisionContactTracker
	{
	public:
		struct Statistics
		{
			std::size_t activeBodies = 0;
			std::size_t watchedColliders = 0;
			std::size_t casts = 0;
			std::size_t iterations = 0;
			std::size_t initialPenetrationPairs = 0;
			std::size_t penetrationPairs = 0;
			std::size_t penetrationPairVisits = 0;
			std::size_t penetrationIterations = 0;
			std::size_t penetrationCorrections = 0;
			std::size_t penetrationCyclePeriod = 0;
			std::size_t penetrationSupportAccelerations = 0;
			// Mutually exclusive phase timings, measured in nanoseconds.
			std::uint64_t snapshotNs = 0;
			std::uint64_t staticQueryNs = 0;
			std::uint64_t movingPairNs = 0;
			std::uint64_t advanceResponseNs = 0;
			std::uint64_t publicationNs = 0;
			std::uint64_t penetrationNs = 0;
			std::size_t staticCandidates = 0;
			std::size_t movingPairCandidates = 0;
			std::size_t groundProbes = 0;
			std::size_t stepAttempts = 0;
			std::size_t acceptedSteps = 0;
			std::size_t snapCorrections = 0;
		};

	private:
		friend class Collider;
		using ColliderRegistry = Registry<Component3D, Simulation *>;
		using PenetrationKey = std::tuple<std::uint64_t, std::uint64_t, std::size_t, std::uint64_t, std::uint64_t, std::size_t>;

		struct Watch
		{
			Collider *collider;
			std::weak_ptr<int> lifetime;
		};

		// State and mutation paths for these working sets are documented in
		// KnowledgeBase Projects/Sparkle/Docs/physics-system3d-working-sets.md.
		// Keep reverse indexes event-driven; remove one only with representative
		// benchmark evidence.
		struct PiecewiseMotionState
		{
			std::unordered_set<std::uint64_t> colliders;
			std::unordered_map<std::uint64_t, std::vector<ShapeCasting::Point>> paths;

			void clear() noexcept
			{
				colliders.clear();
				paths.clear();
			}
		};

		Statistics _statistics;
		Vector3 _gravityForce{0, -9.81f, 0};
		PiecewiseMotionState _piecewiseMotion;
		struct MotionState;
		// Numeric contact id -> collider/lifetime and component -> contact id reverse indexes.
		std::unordered_map<std::uint64_t, Watch> _watches;
		std::unordered_map<const Component3D *, std::uint64_t> _watchIds;
		// Event-driven subscriptions and trigger membership for collider filters.
		std::unordered_map<const Component3D *, ContractProvider<const Collider &>::Contract> _groupWatches;
		std::unordered_set<const Component3D *> _triggerColliders;
		// Active surface-contact pairs awaiting penetration resolution.
		std::set<PenetrationKey> _surfaceContacts;
		ColliderRegistry::OnEditionContract _addition;
		ColliderRegistry::OnEditionContract _removal;

		void _watch(Component3D *component);
		void _unwatch(const Component3D *component);
		void _syncWatch(Collider &collider);
		void _unwatchContacts(const Component3D *component);
		void _track(const CollisionHit &hit, bool entering);
		void _advanceMotion(double dt);
		void _advanceWithTriggerEvents(double dt);
		void _solvePenetrations();
		void _updateGrounding(bool beforeMotion, double dt);
		void _probeGround(PhysicsComponent3D &body);
		[[nodiscard]] bool _includes(const Collider &collider) const noexcept;
		[[nodiscard]] static PhysicsComponent3D *_physicalBody(Collider &collider);
		bool _translateBody(PhysicsComponent3D &body, const ShapeCasting::Point &displacement);

	protected:
		void _updateState(UpdateContext &context) override;

	public:
		PhysicsSystem3D();
		void setGravityForce(const Vector3 &gravity);
		[[nodiscard]] const Vector3 &gravityForce() const noexcept;
		void attach(Simulation *engine) override;
		void track(const CollisionHit &hit, bool entering) override;
		[[nodiscard]] const Statistics &statistics() const noexcept;
	};
}
