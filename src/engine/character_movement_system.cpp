#include "motion/character_movement_system.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>
#include <vector>

#include "collision/capsule_collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/transform3d.hpp"
#include "geometry/bounds.hpp"

namespace spk
{
	namespace
	{
		using Vector = Geometry::Vector;
		using Status = CharacterMotor::Status;

		[[nodiscard]] Geometry::Capsule translate(const Geometry::Capsule &capsule, const Vector &delta)
		{
			return {{capsule.spine.start + delta, capsule.spine.end + delta}, capsule.radius};
		}
	}

	void CharacterMovementSystem::attach(EngineHeadless *next)
	{
		if (next != engine())
		{
			_accumulator = 0.0;
		}
		System::attach(next);
	}

	void CharacterMovementSystem::setFixedDelta(double seconds)
	{
		if (!std::isfinite(seconds) || seconds <= 0.0 || seconds > 1.0)
		{
			throw Exception("Character fixed delta must be finite and in (0, 1]");
		}
		_fixedDelta = seconds;
		_accumulator = 0.0;
	}

	double CharacterMovementSystem::fixedDelta() const noexcept
	{
		return _fixedDelta;
	}

	void CharacterMovementSystem::_updateState(UpdateContext &context)
	{
		const double elapsed = std::chrono::duration<double>(context.deltaTime).count();
		if (!std::isfinite(elapsed) || elapsed <= 0.0)
		{
			return;
		}
		// Bound catch-up work. Time in excess of the configured catch-up
		// window is discarded rather than increasing the simulation delta.
		_accumulator = std::min(_accumulator + elapsed, _fixedDelta * _maxCatchupTicks);
		while (_accumulator >= _fixedDelta)
		{
			tick();
			_accumulator -= _fixedDelta;
		}
	}

	void CharacterMovementSystem::tick()
	{
		if (engine() == nullptr)
		{
			return;
		}
		auto *collision = engine()->getSystem<CollisionSystem>();
		if (collision == nullptr)
		{
			return;
		}
		using ControllerRegistry = Registry<CharacterController, EngineHeadless *>;
		const auto &registered = ControllerRegistry::instance().elements(engine());
		std::vector<std::pair<std::uint64_t, CharacterController *>> work;
		work.reserve(registered.size());
		for (auto *controller : registered)
		{
			work.emplace_back(controller->_serial, controller);
		}
		std::sort(work.begin(), work.end());
		for (const auto &[serial, controller] : work)
		{
			// A transform edition callback may remove another controller.
			// Validate the registry membership and construction serial before
			// dereferencing a pointer saved in the work container.
			const auto &current = ControllerRegistry::instance().elements(engine());
			if (!current.contains(controller) || controller->_serial != serial || !controller->isEffectivelyActive() || controller->owner() == nullptr)
			{
				continue;
			}
			auto &owner = *controller->owner();
			const auto controllers = owner.getComponents<CharacterController>();
			const auto solidCapsule = [](CapsuleCollider *capsule) {
				return capsule->isEffectivelyActive() && capsule->mode() == Collider::Mode::Solid;
			};
			const auto capsules = owner.getComponents<CapsuleCollider>(solidCapsule);
			if (controllers.size() != 1 || capsules.size() != 1 || owner.transform().modelMatrix() != owner.transform().localModelMatrix())
			{
				controller->_lastResult = {Status::InvalidInput, {}, controller->_state};
				continue;
			}
			// Sequential owner-thread commits deliberately use a fresh scene.
			// A later blocking character sees earlier validated movement.
			const auto scene = collision->capture();
			const auto key = collision->key(*capsules.front());
			const auto region = key ? scene.region(*key) : std::nullopt;
			if (!region || !std::holds_alternative<Geometry::Capsule>(*region))
			{
				controller->_lastResult = {Status::InvalidInput, {}, controller->_state};
				continue;
			}
			CollisionSystem::Filter filter;
			filter.sourceCollider = key;
			filter.triggers = false;
			filter.queryOnly = false;
			const auto capsule = std::get<Geometry::Capsule>(*region);
			const Vector start = owner.transform().position();
			CharacterMotor::Result proposal;
			const bool teleporting = controller->_teleport.has_value();
			if (teleporting)
			{
				const Vector delta = Vector(*controller->_teleport) - start;
				proposal.status = CharacterMotor::validatePose(scene, translate(capsule, delta), filter);
				proposal.displacement = proposal.status == Status::Complete ? delta : Vector{};
				proposal.state = proposal.status == Status::Complete ? CharacterMotor::State{} : controller->_state;
				controller->_teleport.reset();
			}
			else
			{
				auto intent = controller->_intent;
				if (controller->_routeFollower.status() != Navigation::RouteFollower::Status::Idle)
				{
					const auto &bottom = capsule.spine.start.y <= capsule.spine.end.y ? capsule.spine.start : capsule.spine.end;
					const Vector foot = bottom - Vector{0.0, capsule.radius, 0.0};
					intent.planarVelocity = controller->_routeFollower.update(controller->_navigationGraph, foot, controller->_state.grounded, _fixedDelta);
				}
				proposal = CharacterMotor::step(scene, capsule, controller->_config, intent, controller->_state, _fixedDelta, filter);
			}
			controller->_intent.jump = false;
			if (proposal.status != Status::Complete)
			{
				controller->_lastResult = proposal;
				continue;
			}
			const Vector proposed = start + proposal.displacement;
			const Vector3 rounded = proposed;
			const Vector actual = Vector(rounded) - start;
			const auto correction = actual - proposal.displacement;
			// Float Transform3D conversion can otherwise move a character
			// slightly beyond its certified double-precision stopping point.
			const auto roundedStatus = CharacterMotor::validatePose(scene, translate(capsule, actual), filter);
			const auto correctionCast = scene.cast(translate(capsule, proposal.displacement), correction, filter);
			if (roundedStatus != Status::Complete || (!teleporting && (correctionCast.status != CollisionSystem::Status::Complete || !correctionCast.hitContainer.empty())))
			{
				controller->_lastResult = {Status::Indeterminate, {}, controller->_state};
				continue;
			}
			proposal.displacement = actual;
			controller->_state = proposal.state;
			controller->_lastResult = proposal;
			// No use of controller or owner after place(): edition callbacks
			// can remove entities and components.
			owner.transform().place(rounded);
		}
	}
}
