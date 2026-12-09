#include "engine/physics_system3d.hpp"

#include "../collision/mesh_contact.hpp"

#include "collision/collider.hpp"
#include "collision/constants.hpp"
#include "collision/penetration_solver.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/physics_constants.hpp"
#include "engine/transform3d.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <functional>
#include <limits>
#include <map>
#include <numbers>
#include <stdexcept>
#include <typeinfo>
#include <unordered_set>
#include <utility>
#include <vector>

namespace spk
{
	namespace
	{
		using Point = ShapeCasting::Point;
		using Clock = std::chrono::steady_clock;

		Point worldPoint(const Matrix4x4 &matrix, const Vector3 &point)
		{
			return {
				matrix[0][0] * static_cast<double>(point.x) + matrix[1][0] * static_cast<double>(point.y) + matrix[2][0] * static_cast<double>(point.z) + matrix[3][0],
				matrix[0][1] * static_cast<double>(point.x) + matrix[1][1] * static_cast<double>(point.y) + matrix[2][1] * static_cast<double>(point.z) + matrix[3][1],
				matrix[0][2] * static_cast<double>(point.x) + matrix[1][2] * static_cast<double>(point.y) + matrix[2][2] * static_cast<double>(point.z) + matrix[3][2]};
		}

		template <typename Shape>
		std::optional<Point> translation(const Shape &before, const Shape &after)
		{
			if (!before.shape || !after.shape || before.shape->vertices().data() != after.shape->vertices().data() ||
				before.shape->indices().data() != after.shape->indices().data())
			{
				return std::nullopt;
			}
			for (std::size_t column = 0; column < 3; ++column)
			{
				for (std::size_t row = 0; row < 3; ++row)
				{
					if (before.transform[column][row] != after.transform[column][row])
					{
						return std::nullopt;
					}
				}
			}
			return worldPoint(after.transform, {}) - worldPoint(before.transform, {});
		}

		template <typename Shapes, typename Shape>
		auto matchingPart(const Shapes &shapes, const Shape &part)
		{
			return std::ranges::find_if(shapes, [&](const auto &candidate) {
				return candidate.participant.elementId == part.participant.elementId && candidate.participant.geometryIndex == part.participant.geometryIndex;
			});
		}

		std::uint64_t elapsedNs(Clock::time_point start)
		{
			return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
		}

		bool walkable(const Point &normal, double degrees)
		{
			return normal.y >= std::cos(degrees * std::numbers::pi_v<double> / 180.0) - Physics::Constants::WalkableNormalTolerance;
		}

		Point scaled(const Point &value, double factor)
		{
			return value * Point{factor, factor, factor};
		}

		Point surfaceVelocity(const Point &velocity, const Point &normal, double speed)
		{
			const double squared = normal.dot(normal);
			if (squared <= Physics::Constants::MotionContactTolerance)
			{
				return velocity;
			}
			const auto tangent = velocity - scaled(normal, velocity.dot(normal) / squared);
			const auto length = tangent.length();
			return length > Physics::Constants::MotionContactTolerance ? scaled(tangent, speed / length) : Point{};
		}

		Quaternion rotationDelta(const Point &rotation)
		{
			const double angle = rotation.length();
			if (angle == 0)
			{
				return Quaternion::identity();
			}
			const double factor = std::sin(angle / 2) / angle;
			return Quaternion(static_cast<float>(rotation.x * factor), static_cast<float>(rotation.y * factor), static_cast<float>(rotation.z * factor), static_cast<float>(std::cos(angle / 2)));
		}

		const Transform3D *parentTransform(const Entity &entity)
		{
			return entity.parent() == nullptr ? nullptr : entity.parent()->getComponent<Transform3D>();
		}

		std::size_t transformDepth(const Entity &entity)
		{
			std::size_t depth = 0;
			for (auto *parent = entity.parent(); parent != nullptr && parent->getComponent<Transform3D>() != nullptr; parent = parent->parent())
			{
				++depth;
			}
			return depth;
		}

		// World-space rigid rotation is representable by a local TRS beneath
		// a proper similarity transform, but not beneath shear or nonuniform scale.
		bool supportsRigidRotation(const Transform3D &parent)
		{
			const auto &matrix = parent.modelMatrix();
			const Point x{matrix[0][0], matrix[0][1], matrix[0][2]};
			const Point y{matrix[1][0], matrix[1][1], matrix[1][2]};
			const Point z{matrix[2][0], matrix[2][1], matrix[2][2]};
			const double squared = x.dot(x);
			const double tolerance = squared * Physics::Constants::RigidParentRelativeTolerance;
			const auto scale = parent.scale(ReferenceFrame::World);
			return scale.x > 0 && scale.y > 0 && scale.z > 0 && squared > 0 && std::abs(y.dot(y) - squared) <= tolerance && std::abs(z.dot(z) - squared) <= tolerance && std::abs(x.dot(y)) <= tolerance && std::abs(x.dot(z)) <= tolerance && std::abs(y.dot(z)) <= tolerance && x.cross(y).dot(z) > 0;
		}
	}

	struct PhysicsSystem3D::MotionState
	{
		PhysicsComponent3D *component;
		std::weak_ptr<int> lifetime;
		Entity3D *entity;
		Point position;
		Quaternion orientation;
		Point velocity;
		Point angular;
		std::vector<Collider::ContactShape> shapes;
		std::size_t depth;
		Point initialPosition{};
		bool walking = false;
		bool piecewise = false;
		bool trackPath = false;
		bool rotated = false;
		std::vector<Point> path{};
		std::optional<Point> stepVelocity{};

		void recordTranslation()
		{
			if (trackPath)
			{
				const auto offset = position - initialPosition;
				if (path.empty() || path.back() != offset)
				{
					path.push_back(offset);
				}
			}
		}

		void translate(const Point &displacement)
		{
			for (auto &shape : shapes)
			{
				shape.transform = ShapeCasting::transformAt(shape.transform, {displacement, {}, position}, 1);
				shape.bounds = shape.shape ? ShapeCasting::bounds(*shape.shape, shape.transform) : ShapeCasting::sweptBounds(shape.bounds, displacement);
			}
			position += displacement;
			recordTranslation();
		}

		[[nodiscard]] ShapeCasting::Motion motion(double dt) const
		{
			return {scaled(velocity, dt), scaled(angular, dt), position};
		}

		void advance(double dt, bool updateShapes)
		{
			if (dt == 0 || (velocity == Point{} && angular == Point{}))
			{
				return;
			}
			const auto step = motion(dt);
			if (updateShapes)
			{
				for (auto &shape : shapes)
				{
					shape.transform = ShapeCasting::transformAt(shape.transform, step, 1);
					shape.bounds = shape.shape ? ShapeCasting::bounds(*shape.shape, shape.transform) : ShapeCasting::motionBounds(shape.bounds, step);
				}
			}
			position += step.translation;
			recordTranslation();
			if (step.rotation != Point{})
			{
				rotated = true;
				orientation = (rotationDelta(step.rotation) * orientation).normalized();
			}
		}
	};

	PhysicsSystem3D::PhysicsSystem3D() :
		System("Physics system 3D")
	{
	}

	bool PhysicsSystem3D::_includes(const Collider &collider) const noexcept
	{
		return !collider.isTrigger() && (PhysicsComponent3D::PhysicsMask & collider.groupMask()).any();
	}

	void PhysicsSystem3D::attach(EngineHeadless *next)
	{
		if (engine() == next)
		{
			return;
		}
		_addition.resign();
		_removal.resign();
		_surfaceContacts.clear();
		_groupWatches.clear();
		_watchIds.clear();
		_watches.clear();
		_triggerColliders.clear();
		System::attach(next);
		if (next == nullptr)
		{
			return;
		}
		auto &registry = ColliderRegistry::instance();
		_addition = registry.subscribeToAddition(next, [this](EngineHeadless *const &, Component3D *component) {
			_watch(component);
		});
		_removal = registry.subscribeToRemoval(next, [this](EngineHeadless *const &, Component3D *component) {
			_unwatch(component);
		});
		for (auto *component : registry.elements(next))
		{
			_watch(component);
		}
	}

	void PhysicsSystem3D::_watch(Component3D *component)
	{
		auto *collider = dynamic_cast<Collider *>(component);
		if (collider == nullptr || _groupWatches.contains(component))
		{
			return;
		}
		_groupWatches.emplace(component, collider->_onGroupEditionContractProvider.subscribe([this, collider](const Collider &) {
			_syncWatch(*collider);
		}));
		_syncWatch(*collider);
	}

	void PhysicsSystem3D::_syncWatch(Collider &value)
	{
		auto *collider = &value;
		if (value.isTrigger())
		{
			_triggerColliders.insert(collider);
		}
		else
		{
			_triggerColliders.erase(collider);
		}
		if (!_includes(value))
		{
			_unwatchContacts(collider);
			return;
		}
		if (_watchIds.contains(collider))
		{
			return;
		}
		const auto id = collider->_contactId;
		_watches.emplace(id, Watch{collider, collider->_contactLifetime});
		_watchIds.emplace(collider, id);
		// Contacts may predate the system or the addition subscription.
		for (const auto &[key, contact] : collider->_contacts)
		{
			if (!contact.otherLifetime.expired())
			{
				_track(contact.hit, true);
			}
		}
	}

	void PhysicsSystem3D::_unwatch(const Component3D *component)
	{
		_triggerColliders.erase(component);
		_groupWatches.erase(component);
		_unwatchContacts(component);
	}

	void PhysicsSystem3D::_unwatchContacts(const Component3D *component)
	{
		// Registry removal can occur in the Component3D base destructor.
		// Never downcast or dereference the removed object here.
		const auto found = _watchIds.find(component);
		if (found == _watchIds.end())
		{
			return;
		}
		const auto id = found->second;
		_watchIds.erase(found);
		_watches.erase(id);
		std::erase_if(_surfaceContacts, [id](const PenetrationKey &key) {
			return std::get<0>(key) == id || std::get<3>(key) == id;
		});
	}

	void PhysicsSystem3D::_track(const CollisionHit &hit, bool entering)
	{
		const auto &first = hit.self.colliderId < hit.other.colliderId ? hit.self : hit.other;
		const auto &second = hit.self.colliderId < hit.other.colliderId ? hit.other : hit.self;
		const PenetrationKey key{first.colliderId, first.elementId, first.geometryIndex, second.colliderId, second.elementId, second.geometryIndex};
		if (!entering)
		{
			_surfaceContacts.erase(key);
		}
		else
		{
			const auto a = _watches.find(first.colliderId);
			const auto b = _watches.find(second.colliderId);
			if (a != _watches.end() && b != _watches.end() && !a->second.lifetime.expired() && !b->second.lifetime.expired() &&
				_includes(*a->second.collider) && _includes(*b->second.collider))
			{
				_surfaceContacts.insert(key);
			}
		}
	}

	PhysicsComponent3D *PhysicsSystem3D::_physicalBody(Collider &collider)
	{
		// Passive descendants belong to the nearest active physical ancestor.
		for (Entity *entity = collider.owner(); entity != nullptr && entity->getComponent<Transform3D>() != nullptr; entity = entity->parent())
		{
			auto *physics = entity->getComponent<PhysicsComponent3D>();
			if (physics != nullptr && physics->isEffectivelyActive())
			{
				return physics;
			}
		}
		return nullptr;
	}

	bool PhysicsSystem3D::_translateBody(PhysicsComponent3D &body, const Point &displacement)
	{
		auto *entity = body.owner();
		if (entity == nullptr || body.context() != engine() || !body.isEffectivelyActive() || displacement == Point{})
		{
			return false;
		}
		auto localPosition = [](const Entity3D &owner, const Vector3 &world) {
			const auto *parent = parentTransform(owner);
			if (parent == nullptr)
			{
				return world;
			}
			const auto local = parent->inverseModelMatrix() * Vector4{world.x, world.y, world.z, 1};
			return Vector3{local.x, local.y, local.z};
		};
		const auto *parent = parentTransform(*entity);
		auto &transform = entity->transform();
		const auto world = Vector3(Point(transform.position(parent == nullptr ? ReferenceFrame::Local : ReferenceFrame::World)) + displacement);
		const auto destination = parent == nullptr ? world : localPosition(*entity, world);
		if (!std::isfinite(destination.x) || !std::isfinite(destination.y) || !std::isfinite(destination.z) || destination == entity->transform().position())
		{
			return false;
		}

		// A leaf cannot have independent descendants to preserve. Keep the
		// same synchronous transform and angular-request publication.
		if (entity->children().empty())
		{
			body.setAngularVelocity({});
			transform.place(destination);
			return true;
		}

		struct IndependentChild
		{
			PhysicsComponent3D *component;
			std::weak_ptr<int> lifetime;
			Entity3D *entity;
			Vector3 position;
		};
		std::vector<IndependentChild> children;
		const auto collect = [&](const auto &self, Entity &parent) -> void {
			for (auto *child : parent.children())
			{
				if (child == nullptr || child->getComponent<Transform3D>() == nullptr)
				{
					continue;
				}
				auto *physics = child->getComponent<PhysicsComponent3D>();
				if (physics != nullptr && physics->isEffectivelyActive())
				{
					auto *owner = physics->owner();
					(void)parentTransform(*owner)->inverseModelMatrix();
					children.push_back({physics, physics->_lifetime, owner, owner->transform().position(ReferenceFrame::World)});
				}
				else
				{
					self(self, *child);
				}
			}
		};
		collect(collect, *entity);
		// Stop the angular request that may have caused a residual overlap.
		// Do not inject a velocity or impulse as part of position correction.
		body.setAngularVelocity({});
		entity->transform().place(destination);
		for (const auto &child : children)
		{
			if (!child.lifetime.expired() && child.component->context() == engine() && child.component->owner() == child.entity)
			{
				child.entity->transform().place(localPosition(*child.entity, child.position));
			}
		}
		return true;
	}

	void PhysicsSystem3D::_solvePenetrations()
	{
		std::vector<PenetrationKey> pairs;
		std::vector<Collider::ContactShape> sourceMeshes, targetMeshes;
		const auto geometry = [](const Collider &collider, std::uint64_t element, std::size_t index, std::vector<Collider::ContactShape> &meshes) -> const Collider::ContactShape * {
			meshes.clear();
			collider._collectContactShapes(meshes);
			const auto part = std::ranges::find_if(meshes, [&](const Collider::ContactShape &mesh) {
				return mesh.participant.elementId == element && mesh.participant.geometryIndex == index;
			});
			return part != meshes.end() && part->shape ? &*part : nullptr;
		};
		// Only simple fixed-obstacle constraints are eligible for cycle detection.
		// Dynamic pairs and hierarchies retain the full iterative solver.
		using CorrectionState = std::tuple<PenetrationKey, Vector3, Vector3, Point, Point>;
		std::vector<CorrectionState> pass, previous, older;
		for (std::size_t iteration = 0; !_surfaceContacts.empty() && iteration < Physics::Constants::MaxPenetrationIterations; ++iteration)
		{
			bool changed = false;
			// Transform publication emits Entry/Exit synchronously. Iterate
			// a snapshot of keys and look up fresh contact geometry each time.
			pairs.assign(_surfaceContacts.begin(), _surfaceContacts.end());
			pass.clear();
			_statistics.penetrationPairs = 0;
			bool cycleEligible = iteration != 0;
			for (const auto &key : pairs)
			{
				if (!_surfaceContacts.contains(key))
				{
					cycleEligible = false;
					continue;
				}
				const auto &[firstId, firstElement, firstGeometry, secondId, secondElement, secondGeometry] = key;
				const auto first = _watches.find(firstId);
				const auto second = _watches.find(secondId);
				if (first == _watches.end() || second == _watches.end() || first->second.lifetime.expired() || second->second.lifetime.expired())
				{
					cycleEligible = false;
					_surfaceContacts.erase(key);
					continue;
				}
				auto &a = *first->second.collider;
				auto &b = *second->second.collider;
				const auto current = a._contacts.find({secondId, firstElement, firstGeometry, secondElement, secondGeometry});
				if (a.context() != engine() || b.context() != engine() || !a.isEffectivelyActive() || !b.isEffectivelyActive() || current == a._contacts.end() || current->second.otherLifetime.expired())
				{
					cycleEligible = false;
					_surfaceContacts.erase(key);
					continue;
				}
				if (current->second.surfaceSeparationChecked || !_includes(a) || !_includes(b))
				{
					cycleEligible = false;
					continue;
				}
				auto *bodyA = _physicalBody(a);
				auto *bodyB = _physicalBody(b);
				if (bodyA == bodyB)
				{
					cycleEligible = false;
					continue;
				}
				const auto *source = geometry(a, firstElement, firstGeometry, sourceMeshes);
				const auto *target = geometry(b, secondElement, secondGeometry, targetMeshes);
				if (!source || !target)
				{
					cycleEligible = false;
					continue;
				}
				// A grounded traversing body must resolve tiny residual crossings
				// toward the walkable side, not through an oblique slab. The
				// preference is bounded by the existing physical contact band.
				Point preferredDirection{};
				if (bodyA != nullptr && bodyB == nullptr && bodyA->_traversalEnabled() && bodyA->isGrounded())
				{
					preferredDirection = {0, 1, 0};
				}
				else if (bodyB != nullptr && bodyA == nullptr && bodyB->_traversalEnabled() && bodyB->isGrounded())
				{
					preferredDirection = {0, -1, 0};
				}
				const auto separation = MeshContact::separation(*source->shape, source->transform, source->bounds, *target->shape, target->transform, target->bounds, preferredDirection);
				if (!separation)
				{
					// Either collider's next contact refresh replaces this entry.
					current->second.surfaceSeparationChecked = true;
					cycleEligible = false;
					continue;
				}
				const auto displacement = bodyA != nullptr && bodyB != nullptr ? scaled(*separation, 0.5) : *separation;
				const Collision::PenetrationSolver::Correction correction{bodyA != nullptr ? displacement : Point{}, bodyB != nullptr ? -displacement : Point{}};
				++_statistics.penetrationPairs;
				++_statistics.penetrationPairVisits;
				if (iteration == 0)
				{
					++_statistics.initialPenetrationPairs;
				}
				if (cycleEligible)
				{
					const auto *ownerA = a.owner();
					const auto *ownerB = b.owner();
					cycleEligible = (bodyA == nullptr || bodyB == nullptr) && ownerA != nullptr && ownerB != nullptr && parentTransform(*ownerA) == nullptr && parentTransform(*ownerB) == nullptr && ownerA->children().empty() && ownerB->children().empty();
					if (cycleEligible)
					{
						pass.emplace_back(key, ownerA->transform().position(), ownerB->transform().position(), correction.self, correction.other);
					}
				}
				const std::weak_ptr<int> lifetimeB = bodyB == nullptr ? std::weak_ptr<int>{} : bodyB->_lifetime;
				bool moved = bodyA != nullptr && _translateBody(*bodyA, correction.self);
				if (!lifetimeB.expired())
				{
					moved = _translateBody(*bodyB, correction.other) || moved;
				}
				if (moved)
				{
					++_statistics.penetrationCorrections;
					changed = true;
				}
			}
			if (!changed)
			{
				break;
			}
			++_statistics.penetrationIterations;
			if (!cycleEligible || pass.size() != pairs.size())
			{
				previous.clear();
				older.clear();
				continue;
			}
			const std::size_t period = pass == previous ? 1 : (pass == older ? 2 : 0);
			const auto remaining = Physics::Constants::MaxPenetrationIterations - iteration - 1;
			// Skip only whole repeated cycles, retaining the final phase of the
			// bounded solver. Unresolved pairs remain tracked for the next tick.
			if (period != 0 && remaining != 0 && remaining % period == 0)
			{
				_statistics.penetrationCyclePeriod = period;
				break;
			}
			older.swap(previous);
			previous.swap(pass);
		}
		if (_surfaceContacts.empty())
		{
			_statistics.penetrationPairs = 0;
		}
	}

	void PhysicsSystem3D::setGravityForce(const Vector3 &gravity)
	{
		if (!std::isfinite(gravity.x) || !std::isfinite(gravity.y) || !std::isfinite(gravity.z))
		{
			throw std::invalid_argument("Gravity acceleration must be finite");
		}
		_gravityForce = gravity;
	}

	const Vector3 &PhysicsSystem3D::gravityForce() const noexcept
	{
		return _gravityForce;
	}

	void PhysicsSystem3D::_probeGround(PhysicsComponent3D &body)
	{
		++_statistics.groundProbes;
		std::vector<Collider::ContactShape> shapes;
		std::vector<const Collider *> sources;
		const auto collect = [&](const auto &self, Entity &entity) -> void {
			for (const auto *collider : entity.getComponents<Collider>())
			{
				if (collider->isEffectivelyActive() && collider->hasGeometry() && _includes(*collider))
				{
					collider->_collectContactShapes(shapes);
					sources.push_back(collider);
				}
			}
			for (auto *child : entity.children())
			{
				if (child != nullptr && child->getComponent<Transform3D>() != nullptr)
				{
					const auto *physics = child->getComponent<PhysicsComponent3D>();
					if (physics == nullptr || !physics->isEffectivelyActive())
					{
						self(self, *child);
					}
				}
			}
		};
		collect(collect, *body.owner());
		const Point down{0, -Collision::Constants::ContactTolerance, 0};
		const Collider *support = nullptr;
		Point normal{};
		double best = 1.0;
		bool unresolved = false;
		std::vector<Collider::ContactShape> targets;
		const auto *previous = body._grounded.support();
		const auto query = services(engine())->colliders;
		for (const auto &source : shapes)
		{
			if (!source.shape || source.participant.collider == nullptr)
			{
				continue;
			}
			const auto *collider = source.participant.collider;
			auto filter = collider->contactFilter();
			filter.groups = PhysicsComponent3D::PhysicsMask;
			const auto swept = ShapeCasting::sweptBounds(source.bounds, down);
			query->query(swept, filter, [&](const Collider &candidate) {
				++_statistics.staticCandidates;
				if (!_includes(candidate) || _physicalBody(const_cast<Collider &>(candidate)) == &body ||
					!collider->_acceptsContact(candidate) || !candidate._acceptsContact(*collider))
				{
					return true;
				}
				targets.clear();
				candidate._collectContactShapes(targets);
				for (const auto &target : targets)
				{
					if (!swept.overlaps(target.bounds))
					{
						continue;
					}
					if (!target.shape)
					{
						unresolved = true;
						continue;
					}
					++_statistics.casts;
					const auto hit = MeshContact::castBlocking(*source.shape, source.transform, source.bounds, *target.shape, target.transform, target.bounds, down, true, MeshContact::SupportMode::Ground);
					if (hit.status == ShapeCasting::Status::Unsupported || hit.status == ShapeCasting::Status::NonConvergent)
					{
						unresolved = true;
					}
					if ((hit.status != ShapeCasting::Status::Impact && hit.status != ShapeCasting::Status::InitialContact) ||
						!hit.normal || !walkable(*hit.normal, body.maxSlopeAngle()))
					{
						continue;
					}
					const bool prefer = support == nullptr || &candidate == previous || (support != previous && (hit.time < best || (hit.time == best && candidate._contactId < support->_contactId)));
					if (prefer)
					{
						support = &candidate;
						normal = *hit.normal;
						best = hit.time;
					}
				}
				return true;
			});
		}
		if (unresolved)
		{
			support = nullptr;
		}
		const std::weak_ptr<int> lifetime = body._lifetime;
		const std::weak_ptr<int> supportLifetime = support == nullptr ? std::weak_ptr<int>{} : support->_contactLifetime;
		// A contact can first be discovered by the grounding probe, including
		// an impact at the very end of a tick. Do not turn the falling speed
		// into a walking-speed bonus on the next tick.
		if (support != nullptr && previous == nullptr)
		{
			const Point velocity(body.velocity());
			if (velocity.y < -Physics::Constants::MotionContactTolerance && velocity.dot(normal) < -Physics::Constants::WalkableNormalTolerance * velocity.length())
			{
				const Point horizontal{velocity.x, 0, velocity.z};
				body.setVelocity(Vector3(surfaceVelocity(horizontal, normal, horizontal.length())));
			}
		}
		body._groundDirty = false;
		if (body._grounded._support != support || (body._grounded._support != nullptr && previous == nullptr))
		{
			body._clearGrounding();
			if (lifetime.expired() || body.context() != engine() || body.owner() == nullptr)
			{
				return;
			}
			if (support != nullptr && !supportLifetime.expired())
			{
				// Check the registry again after arbitrary OnUngrounded callbacks.
				const auto watched = _watchIds.find(support);
				if (watched != _watchIds.end())
				{
					const_cast<Collider *>(support)->_supportedObjects.insert(&body);
					body._grounded._support = support;
					body._grounded._supportLifetime = support->_contactLifetime;
					body._grounded._normal = Vector3(normal);
					body._supportEdition = const_cast<Collider *>(support)->subscribeToEdition([&body](const Collider &) {
						body._groundDirty = true;
					});
					body._groundDirty = false;
					body._grounded._onGrounded.triggerAll(support);
				}
			}
		}
		else if (support != nullptr)
		{
			body._grounded._normal = Vector3(normal);
		}
		if (lifetime.expired() || body.context() != engine())
		{
			return;
		}
		const auto sameSource = [](const Collider *source, const PhysicsComponent3D::GroundSource &watch) {
			return source == watch.collider && !watch.lifetime.expired();
		};
		const bool sameSources = sources.size() == body._groundShapeEditions.size() && std::equal(sources.begin(), sources.end(), body._groundShapeEditions.begin(), sameSource);
		if (sameSources && body.isGrounded())
		{
			body._refreshRegistration();
			return;
		}
		body._groundShapeEditions.clear();
		if (body.isGrounded())
		{
			for (const auto *source : sources)
			{
				if (_watchIds.contains(source))
				{
					auto edition = const_cast<Collider *>(source)->subscribeToEdition([&body](const Collider &) {
						body._groundDirty = true;
					});
					body._groundShapeEditions.push_back({source, source->_contactLifetime, std::move(edition)});
				}
			}
		}
		body._refreshRegistration();
	}

	void PhysicsSystem3D::_updateGrounding(bool beforeMotion, double dt)
	{
		const auto &active = PhysicsComponent3D::_active();
		const auto found = active.find(engine());
		if (found == active.end())
		{
			return;
		}
		std::vector<std::pair<PhysicsComponent3D *, std::weak_ptr<int>>> bodies;
		for (auto *body : found->second)
		{
			if (body->owner() != nullptr && (body->_traversalEnabled() || body->_grounded._support != nullptr))
			{
				bodies.emplace_back(body, body->_lifetime);
			}
		}
		for (const auto &[body, lifetime] : bodies)
		{
			if (lifetime.expired() || body->context() != engine() || body->owner() == nullptr)
			{
				continue;
			}
			if (!body->isEffectivelyActive())
			{
				body->_clearGrounding();
				if (!lifetime.expired())
				{
					body->_refreshRegistration();
				}
				continue;
			}
			const auto *support = body->_grounded.support();
			const bool invalidSource = std::any_of(body->_groundShapeEditions.begin(), body->_groundShapeEditions.end(), [&](const PhysicsComponent3D::GroundSource &source) {
				return source.lifetime.expired() || source.collider->context() != engine() || !source.collider->isEffectivelyActive() || !_includes(*source.collider);
			});
			const bool invalid = support == nullptr || support->context() != engine() || !support->isEffectivelyActive() || !_includes(*support) || invalidSource;
			if (body->_groundDirty || invalid || (!beforeMotion && body->_groundProbeAfterMotion))
			{
				_probeGround(*body);
			}
			if (lifetime.expired() || body->context() != engine() || !body->isEffectivelyActive())
			{
				continue;
			}
			if (beforeMotion)
			{
				if (body->isGravityEnabled() && !body->isGrounded())
				{
					body->addVelocity(Vector3(scaled(Point(_gravityForce), dt)));
				}
				body->_groundProbeAfterMotion = body->hasMotion();
			}
			else
			{
				body->_groundProbeAfterMotion = false;
			}
		}
	}

	const PhysicsSystem3D::Statistics &PhysicsSystem3D::statistics() const noexcept
	{
		return _statistics;
	}

	void PhysicsSystem3D::_updateState(UpdateContext &context)
	{
		_statistics = {};
		_piecewiseColliders.clear();
		_piecewisePaths.clear();
		_statistics.watchedColliders = _watches.size();
		const double dt = std::chrono::duration<double>(context.deltaTime).count();
		if (engine() == nullptr || dt <= 0)
		{
			return;
		}
		const auto penetrationStart = Clock::now();
		_solvePenetrations();
		_statistics.penetrationNs = elapsedNs(penetrationStart);
		_updateGrounding(true, dt);
		_advanceWithTriggerEvents(dt);
		if (_statistics.activeBodies != 0)
		{
			const auto residualStart = Clock::now();
			_solvePenetrations();
			_statistics.penetrationNs += elapsedNs(residualStart);
		}
		_updateGrounding(false, dt);
	}

	void PhysicsSystem3D::_advanceWithTriggerEvents(double dt)
	{
		// Publish contact callbacks only after all predicted poses are committed.
		// In particular, a callback may change another body's velocity.
		const auto advance = [&] {
			Collider::_beginContactBatch();
			try
			{
				_advanceMotion(dt);
			} catch (...)
			{
				const auto failure = std::current_exception();
				try
				{
					Collider::_endContactBatch();
				} catch (...)
				{
				}
				std::rethrow_exception(failure);
			}
			Collider::_endContactBatch();
		};
		if (_triggerColliders.empty())
		{
			advance();
			return;
		}

		struct Snapshot
		{
			Collider *collider;
			std::weak_ptr<int> lifetime;
			bool trigger;
			Collider::Filter filter;
			CategoryMask layers, tags, groups;
			Geometry::AxisAlignedBox bounds;
			std::vector<Collider::ContactShape> shapes;
			std::set<std::uint64_t> contacts;
		};
		using Frame = std::map<std::uint64_t, Snapshot>;
		const auto capture = [&] {
			Frame frame;
			for (auto *component : ColliderRegistry::instance().elements(engine()))
			{
				auto *collider = dynamic_cast<Collider *>(component);
				if (collider == nullptr || collider->owner() == nullptr || !collider->isEffectivelyActive() || !collider->hasGeometry())
				{
					continue;
				}
				Snapshot snapshot{collider, collider->_contactLifetime, collider->isTrigger(), collider->contactFilter(), collider->layerMask(), collider->tagMask(), collider->groupMask(), collider->boundingBox(), {}, {}};
				collider->_collectContactShapes(snapshot.shapes);
				for (const auto &[key, contact] : collider->_contacts)
				{
					snapshot.contacts.insert(std::get<0>(key));
				}
				frame.emplace(collider->_contactId, std::move(snapshot));
			}
			return frame;
		};
		const auto matches = [](const Snapshot &source, const Snapshot &target) {
			return (!source.filter.layers || (*source.filter.layers & target.layers).any()) &&
				   (!source.filter.tags || (*source.filter.tags & target.tags).any()) &&
				   (!source.filter.groups || (*source.filter.groups & target.groups).any());
		};
		const auto before = capture();
		std::set<std::pair<std::uint64_t, std::uint64_t>> observed;
		std::vector<Collider::ContactContract> contracts;
		for (const auto &[id, snapshot] : before)
		{
			if (snapshot.trigger)
			{
				contracts.push_back(snapshot.collider->OnEntry().subscribe([&, id](const CollisionHit &hit) {
					observed.emplace(id, hit.other.colliderId);
				}));
			}
		}
		advance();
		const auto after = capture();
		contracts.clear();
		const auto sweptFrame = [&](const Snapshot &initial, const Snapshot &final) {
			auto result = initial.bounds.merged(final.bounds);
			const auto path = _piecewisePaths.find(initial.collider->_contactId);
			if (path != _piecewisePaths.end())
			{
				for (const auto &offset : path->second)
				{
					result = result.merged(ShapeCasting::sweptBounds(initial.bounds, offset));
				}
			}
			return result;
		};

		// The ordinary collider state machine already handles contacts at
		// either endpoint. Only complete, otherwise unseen crossings require
		// a sweep. Use actual relative motion, not the requested velocity.
		for (const auto &[id, initial] : before)
		{
			if (!initial.trigger || initial.lifetime.expired())
			{
				continue;
			}
			const auto finalIt = after.find(id);
			if (finalIt == after.end() || !finalIt->second.trigger)
			{
				continue;
			}
			const auto &final = finalIt->second;
			for (const auto &[otherId, otherInitial] : before)
			{
				const auto otherFinalIt = after.find(otherId);
				if (otherId == id || otherInitial.lifetime.expired() || otherFinalIt == after.end() ||
					(otherInitial.trigger && otherId < id))
				{
					continue;
				}
				const auto &otherFinal = otherFinalIt->second;
				if (final.collider->owner() == otherFinal.collider->owner() ||
					!matches(initial, otherInitial) || !matches(otherInitial, initial) ||
					!matches(final, otherFinal) || !matches(otherFinal, final) ||
					initial.contacts.contains(otherId) || final.contacts.contains(otherId) || observed.contains({id, otherId}) ||
					!sweptFrame(initial, final).overlaps(sweptFrame(otherInitial, otherFinal)))
				{
					continue;
				}
				bool crossed = false;
				for (const auto &part : initial.shapes)
				{
					const auto nextPart = matchingPart(final.shapes, part);
					if (nextPart == final.shapes.end() || !part.shape || part.shape->empty())
					{
						continue;
					}
					const auto movement = translation(part, *nextPart);
					if (!movement)
					{
						continue;
					}
					for (const auto &otherPart : otherInitial.shapes)
					{
						const auto nextOther = matchingPart(otherFinal.shapes, otherPart);
						if (nextOther == otherFinal.shapes.end() || !otherPart.shape || otherPart.shape->empty())
						{
							continue;
						}
						CollisionHit hit{nextPart->participant, nextOther->participant};
						const auto otherMovement = translation(otherPart, *nextOther);
						if (!otherMovement)
						{
							continue;
						}
						bool hitPath = false;
						if (!_piecewiseColliders.contains(id) && !_piecewiseColliders.contains(otherId))
						{
							const auto relative = *otherMovement - *movement;
							hitPath = relative != Point{} && ShapeCasting::sweptBounds(otherPart.bounds, relative).overlaps(part.bounds) && ShapeCasting::cast(*otherPart.shape, otherPart.transform, *part.shape, part.transform, relative).hit();
						}
						else
						{
							// A committed stair/snap path is tested segment by segment
							// against an unchanged stationary counterpart, never by
							// the chord between its endpoints.
							const auto movingPath = _piecewisePaths.find(otherId);
							const auto triggerPath = _piecewisePaths.find(id);
							const bool moveOther = movingPath != _piecewisePaths.end() && !_piecewiseColliders.contains(id) && *movement == Point{};
							const bool moveTrigger = triggerPath != _piecewisePaths.end() && !_piecewiseColliders.contains(otherId) && *otherMovement == Point{};
							if (moveOther || moveTrigger)
							{
								const auto &path = moveOther ? movingPath->second : triggerPath->second;
								const auto &moving = moveOther ? otherPart : part;
								const auto &fixed = moveOther ? part : otherPart;
								const auto actual = moveOther ? *otherMovement : *movement;
								if ((path.back() - actual).length() <= Collision::Constants::ContactTolerance)
								{
									for (std::size_t segment = 1; segment < path.size(); ++segment)
									{
										const auto end = segment + 1 == path.size() ? actual : path[segment];
										const auto displacement = end - path[segment - 1];
										const auto matrix = ShapeCasting::transformAt(moving.transform, {path[segment - 1], {}, {}}, 1);
										const auto bounds = ShapeCasting::bounds(*moving.shape, matrix);
										if (displacement != Point{} && ShapeCasting::sweptBounds(bounds, displacement).overlaps(fixed.bounds) && ShapeCasting::cast(*moving.shape, matrix, *fixed.shape, fixed.transform, displacement).hit())
										{
											hitPath = true;
											break;
										}
									}
								}
							}
						}
						if (!hitPath)
						{
							continue;
						}
						hit.surfaceOnly = true;
						const Collider::Contact contact{hit, otherFinal.lifetime};
						std::swap(hit.self, hit.other);
						const Collider::Contact reciprocal{hit, final.lifetime};
						final.collider->_queueContactEvent(Collider::ContactEvent::Entry, contact);
						otherFinal.collider->_queueContactEvent(Collider::ContactEvent::Entry, reciprocal);
						final.collider->_queueContactEvent(Collider::ContactEvent::Exit, contact);
						otherFinal.collider->_queueContactEvent(Collider::ContactEvent::Exit, reciprocal);
						crossed = true;
						break;
					}
					if (crossed)
					{
						break;
					}
				}
			}
		}
		Collider::_flushContactEvents();
	}

	void PhysicsSystem3D::_advanceMotion(double dt)
	{
		const auto snapshotStart = Clock::now();
		const auto &active = PhysicsComponent3D::_active();
		const auto found = active.find(engine());
		if (found == active.end())
		{
			return;
		}

		std::vector<MotionState> states;
		std::unordered_set<const Entity *> owners;
		std::unordered_set<const Entity *> moving;
		states.reserve(found->second.size());
		owners.reserve(found->second.size());
		moving.reserve(found->second.size());
		auto addState = [&](PhysicsComponent3D &component) {
			auto *entity = component.owner();
			auto &transform = entity->transform();
			const auto depth = transformDepth(*entity);
			const auto frame = depth == 0 ? ReferenceFrame::Local : ReferenceFrame::World;
			states.push_back({&component, component._lifetime, entity, Point(transform.position(frame)), transform.rotation(frame), Point(component.velocity()), Point(component.angularVelocity()), {}, depth});
			auto &state = states.back();
			state.initialPosition = state.position;
			state.trackPath = !_triggerColliders.empty() && component._traversalEnabled();
			state.recordTranslation();
			if (component._traversalEnabled() && component.isGrounded())
			{
				const Point normal(component.grounded().normal());
				const bool rising = state.velocity.y > Physics::Constants::MotionContactTolerance && state.velocity.dot(normal) > Physics::Constants::WalkableNormalTolerance * state.velocity.length();
				state.walking = !rising;
				if (state.walking && std::abs(state.velocity.y) <= Physics::Constants::MotionContactTolerance)
				{
					state.velocity = surfaceVelocity(state.velocity, normal, state.velocity.length());
				}
				else if (state.walking && state.velocity.y < 0 && state.velocity.dot(normal) < -Physics::Constants::WalkableNormalTolerance * state.velocity.length())
				{
					// A downward command into an existing support is not
					// tangential walking speed. Discard its falling component.
					const Point horizontal{state.velocity.x, 0, state.velocity.z};
					state.velocity = surfaceVelocity(horizontal, normal, horizontal.length());
				}
			}
			owners.insert(entity);
		};
		for (auto *component : found->second)
		{
			if (component->isEffectivelyActive() && component->owner() != nullptr && component->hasMotion())
			{
				addState(*component);
			}
		}
		_statistics.activeBodies = states.size();
		if (states.empty())
		{
			return;
		}

		// Passive descendants form part of the same rigid body. An active
		// descendant physics component defines a separate world-space body.
		// Include stationary child bodies only when their parent is moving.
		for (std::size_t i = 0; i < states.size(); ++i)
		{
			auto *root = states[i].entity;
			std::vector<Collider::ContactShape> shapes;
			const auto collect = [&](const auto &self, Entity &entity) -> void {
				moving.insert(&entity);
				for (const auto *collider : entity.getComponents<Collider>())
				{
					if (collider->isEffectivelyActive() && collider->hasGeometry() && _includes(*collider))
					{
						collider->_collectContactShapes(shapes);
					}
				}
				for (auto *child : entity.children())
				{
					if (child == nullptr || child->getComponent<Transform3D>() == nullptr || owners.contains(child))
					{
						continue;
					}
					auto *physics = child->getComponent<PhysicsComponent3D>();
					if (physics != nullptr && physics->isEffectivelyActive())
					{
						addState(*physics);
					}
					else
					{
						self(self, *child);
					}
				}
			};
			collect(collect, *root);
			states[i].shapes = std::move(shapes);
		}
		for (const auto &state : states)
		{
			const auto *parent = parentTransform(*state.entity);
			if (parent == nullptr)
			{
				continue;
			}
			(void)parent->inverseModelMatrix();
			bool rotating = state.angular != Point{};
			for (auto *ancestor = state.entity->parent(); ancestor != nullptr && ancestor->getComponent<Transform3D>() != nullptr; ancestor = ancestor->parent())
			{
				const auto *physics = ancestor->getComponent<PhysicsComponent3D>();
				rotating = rotating || (physics != nullptr && physics->isEffectivelyActive() && physics->angularVelocity() != Vector3{});
			}
			if (rotating && !supportsRigidRotation(*parent))
			{
				throw std::logic_error("World-space physics rotation requires a parent without shear, reflection or nonuniform scale");
			}
		}
		const bool traversing = std::any_of(states.begin(), states.end(), [](const MotionState &state) {
			return state.component->_traversalEnabled();
		});
		const bool hierarchical = std::any_of(states.begin(), states.end(), [](const MotionState &state) {
			return state.depth != 0;
		});
		if (hierarchical || traversing)
		{
			std::stable_sort(states.begin(), states.end(), [traversing](const MotionState &a, const MotionState &b) {
				if (a.depth != b.depth || !traversing)
				{
					return a.depth < b.depth;
				}
				const auto first = a.shapes.empty() ? std::uint64_t{} : a.shapes.front().participant.colliderId;
				const auto second = b.shapes.empty() ? std::uint64_t{} : b.shapes.front().participant.colliderId;
				return first < second;
			});
		}

		const auto query = services(engine())->colliders;
		struct Contact
		{
			std::size_t first;
			std::size_t second;
			ShapeCasting::Result result;
			bool angular;
		};
		constexpr auto Static = (std::numeric_limits<std::size_t>::max)();
		struct Sweep
		{
			std::size_t index;
			Geometry::AxisAlignedBox bounds;
		};
		std::vector<Contact> contacts;
		std::vector<Sweep> sweeps;
		std::vector<Collider::ContactShape> targets;
		sweeps.reserve(states.size());
		double remaining = dt;

		// The predicted moving-body index is shared by all trials in the
		// current phase. A prefix maximum makes interval queries conservative
		// even when collider widths differ. No second persistent BVH is needed.
		std::vector<Sweep> traversalSweeps;
		std::vector<float> traversalPrefixMax;
		bool traversalIndexValid = false;
		double traversalHorizon = 0;
		const auto prepareTraversalIndex = [&](double horizon) {
			if (traversalIndexValid && horizon == traversalHorizon)
			{
				return;
			}
			traversalSweeps.clear();
			traversalPrefixMax.clear();
			for (std::size_t i = 0; i < states.size(); ++i)
			{
				const auto &state = states[i];
				if (state.shapes.empty())
				{
					continue;
				}
				const auto motion = state.motion(horizon);
				auto bounds = ShapeCasting::motionBounds(state.shapes.front().bounds, motion);
				for (std::size_t shape = 1; shape < state.shapes.size(); ++shape)
				{
					bounds = bounds.merged(ShapeCasting::motionBounds(state.shapes[shape].bounds, motion));
				}
				if (horizon == 0 && state.walking && !state.stepVelocity)
				{
					const double crestHeight = (std::max)(0.0, state.position.y - state.initialPosition.y);
					const double height = (std::max)(static_cast<double>(state.component->stepHeight()), crestHeight);
					bounds = ShapeCasting::sweptBounds(bounds, {0, -height, 0});
				}
				traversalSweeps.push_back({i, bounds});
			}
			std::sort(traversalSweeps.begin(), traversalSweeps.end(), [](const Sweep &a, const Sweep &b) {
				return a.bounds.minimum.x == b.bounds.minimum.x ? a.index < b.index : a.bounds.minimum.x < b.bounds.minimum.x;
			});
			float maximum = -std::numeric_limits<float>::infinity();
			for (const auto &sweep : traversalSweeps)
			{
				maximum = (std::max)(maximum, sweep.bounds.maximum.x);
				traversalPrefixMax.push_back(maximum);
			}
			traversalHorizon = horizon;
			traversalIndexValid = true;
		};

		// Speculative traversal uses the same blocking mesh cast and bilateral
		// filters as ordinary motion. No speculative pose is published.
		const auto traversalCast = [&](std::size_t index, const std::vector<Collider::ContactShape> &shapes, const Point &displacement, double horizon, MeshContact::SupportMode supportMode = MeshContact::SupportMode::None) {
			prepareTraversalIndex(horizon);
			ShapeCasting::Result best;
			double earliest = 1;
			bool unresolved = false;
			for (const auto &source : shapes)
			{
				if (!source.shape || source.participant.collider == nullptr)
				{
					unresolved = true;
					continue;
				}
				const auto *sourceCollider = source.participant.collider;
				const auto swept = ShapeCasting::sweptBounds(source.bounds, displacement);
				const auto test = [&](const Collider::ContactShape &target) {
					if (!target.shape || target.participant.collider == nullptr)
					{
						unresolved = true;
						return;
					}
					const auto *targetCollider = target.participant.collider;
					if (!sourceCollider->_acceptsContact(*targetCollider) || !targetCollider->_acceptsContact(*sourceCollider))
					{
						return;
					}
					++_statistics.casts;
					const auto hit = MeshContact::castBlocking(*source.shape, source.transform, source.bounds, *target.shape, target.transform, target.bounds, displacement, true, supportMode);
					if (hit.status == ShapeCasting::Status::Miss)
					{
						return;
					}
					if (!hit.hit())
					{
						unresolved = true;
						return;
					}
					if ((hit.status == ShapeCasting::Status::InitialContact || hit.status == ShapeCasting::Status::InitialOverlap) && hit.normal && displacement.dot(*hit.normal) >= -Physics::Constants::MotionContactTolerance)
					{
						return;
					}
					if (!best.hit() || hit.time < earliest || (hit.time == earliest && supportMode != MeshContact::SupportMode::None && hit.normal && (!best.normal || hit.normal->y > best.normal->y)))
					{
						best = hit;
						earliest = hit.time;
					}
				};
				auto filter = sourceCollider->contactFilter();
				filter.groups = PhysicsComponent3D::PhysicsMask;
				query->query(swept, filter, [&](const Collider &candidate) {
					++_statistics.staticCandidates;
					if (moving.contains(candidate.owner()) || !_includes(candidate) || !sourceCollider->_acceptsContact(candidate) || !candidate._acceptsContact(*sourceCollider))
					{
						return true;
					}
					targets.clear();
					candidate._collectContactShapes(targets);
					for (const auto &target : targets)
					{
						if (swept.overlaps(target.bounds))
						{
							test(target);
						}
					}
					return true;
				});
				const auto first = std::lower_bound(traversalPrefixMax.begin(), traversalPrefixMax.end(), swept.minimum.x);
				for (std::size_t candidateIndex = static_cast<std::size_t>(first - traversalPrefixMax.begin()); candidateIndex < traversalSweeps.size(); ++candidateIndex)
				{
					const auto &candidate = traversalSweeps[candidateIndex];
					if (candidate.bounds.minimum.x > swept.maximum.x)
					{
						break;
					}
					if (candidate.index == index || !swept.overlaps(candidate.bounds))
					{
						continue;
					}
					const auto &obstacle = states[candidate.index];
					for (const auto &target : obstacle.shapes)
					{
						const auto *targetCollider = target.participant.collider;
						if (targetCollider != nullptr && (!sourceCollider->_acceptsContact(*targetCollider) || !targetCollider->_acceptsContact(*sourceCollider)))
						{
							continue;
						}
						if (!swept.overlaps(ShapeCasting::motionBounds(target.bounds, obstacle.motion(horizon))))
						{
							continue;
						}
						++_statistics.movingPairCandidates;
						// A simultaneous moving obstacle is not certified by a
						// static stair trial. Keep ordinary CCD in that case.
						if (horizon > 0 && (obstacle.velocity != Point{} || obstacle.angular != Point{}))
						{
							unresolved = true;
						}
						else
						{
							test(target);
						}
					}
				}
			}
			return unresolved ? ShapeCasting::Result{.status = ShapeCasting::Status::Unsupported} : best;
		};
		const auto tryStep = [&](std::size_t index) {
			auto &state = states[index];
			const double height = state.component->stepHeight();
			const Point forward = scaled(Point{state.velocity.x, 0, state.velocity.z}, remaining);
			if (!state.walking || state.stepVelocity || height <= 0 || state.angular != Point{} || forward.length() <= Physics::Constants::MotionContactTolerance || state.shapes.empty())
			{
				return false;
			}
			++_statistics.stepAttempts;
			// Work on a copy until all three segments are certified.
			auto trial = state;
			// Include the existing contact band in the trial, not in the
			// configured step height. Exact-limit treads can round slightly
			// above the lifted feet when world transforms are stored as floats.
			const double clearance = Collision::Constants::ContactTolerance;
			double lift = height + clearance;
			const auto overhead = traversalCast(index, trial.shapes, {0, lift, 0}, remaining);
			if (overhead.status != ShapeCasting::Status::Miss)
			{
				// Full stepHeight is a limit, not a required clearance. A
				// lower ceiling may permit a shorter, fully certified lift.
				if (overhead.status != ShapeCasting::Status::Impact || !overhead.normal || overhead.normal->y >= 0)
				{
					return false;
				}
				lift = lift * std::clamp(overhead.time, 0.0, 1.0) - clearance;
				if (lift <= Collision::Constants::ContactTolerance || traversalCast(index, trial.shapes, {0, lift, 0}, remaining).status != ShapeCasting::Status::Miss)
				{
					return false;
				}
			}
			trial.translate({0, lift, 0});
			if (traversalCast(index, trial.shapes, forward, remaining).status != ShapeCasting::Status::Miss)
			{
				return false;
			}
			trial.translate(forward);
			const Point down{0, -lift, 0};
			const auto landing = traversalCast(index, trial.shapes, down, remaining, MeshContact::SupportMode::StepLanding);
			if ((landing.status != ShapeCasting::Status::Impact && landing.status != ShapeCasting::Status::InitialContact) || !landing.normal || !walkable(*landing.normal, state.component->maxSlopeAngle()))
			{
				return false;
			}
			const auto descent = scaled(down, std::clamp(landing.time, 0.0, 1.0));
			const double rise = lift + descent.y;
			if (rise <= clearance || rise > height + clearance)
			{
				return false;
			}
			trial.translate(descent);
			state.position = trial.position;
			state.shapes = std::move(trial.shapes);
			state.path = std::move(trial.path);
			state.piecewise = true;
			traversalIndexValid = false;
			++_statistics.acceptedSteps;
			state.stepVelocity = Point{state.velocity.x, 0, state.velocity.z};
			state.velocity = {};
			return true;
		};
		_statistics.snapshotNs = elapsedNs(snapshotStart);
		for (std::size_t iteration = 0; remaining > 0 && iteration < Physics::Constants::MaxMotionIterations; ++iteration)
		{
			++_statistics.iterations;
			if (std::all_of(states.begin(), states.end(), [](const MotionState &state) {
					return state.velocity == Point{} && state.angular == Point{};
				}))
			{
				// All bodies are stationary: there is no remaining sweep or
				// relative motion, including after a simultaneous stop.
				break;
			}
			double earliest = 1;
			contacts.clear();
			auto consider = [&](std::size_t a, std::size_t b, const Collider::ContactShape &source, const Collider::ContactShape &target, const ShapeCasting::Motion &motion) {
				const auto *sourceCollider = source.participant.collider;
				const auto *targetCollider = target.participant.collider;
				if (sourceCollider != nullptr && targetCollider != nullptr &&
					(!sourceCollider->_acceptsContact(*targetCollider) || !targetCollider->_acceptsContact(*sourceCollider)))
				{
					return;
				}
				++_statistics.casts;
				ShapeCasting::Result result{.status = ShapeCasting::Status::Unsupported};
				if (source.shape && target.shape)
				{
					if (motion.rotation == Point{})
					{
						const bool surfacePlanes = states[a].component->_traversalEnabled() || (b != Static && states[b].component->_traversalEnabled());
						result = MeshContact::castBlocking(*source.shape, source.transform, source.bounds, *target.shape, target.transform, target.bounds, motion.translation, surfacePlanes);
					}
					else
					{
						result = ShapeCasting::castMotion(*source.shape, source.transform, *target.shape, target.transform, motion);
					}
				}
				if (result.status == ShapeCasting::Status::Miss)
				{
					return;
				}
				if (!result.hit())
				{
					// An unresolved query is not evidence of safe movement.
					result.time = 0;
					result.normal.reset();
				}
				if ((result.status == ShapeCasting::Status::InitialContact || result.status == ShapeCasting::Status::InitialOverlap) && motion.rotation == Point{} && result.normal && motion.translation.dot(*result.normal) >= -Physics::Constants::MotionContactTolerance)
				{
					return;
				}
				const double time = std::clamp(result.time, 0.0, 1.0);
				if (time < earliest - Physics::Constants::MotionContactTolerance)
				{
					earliest = time;
					contacts.clear();
				}
				if (time <= earliest + Physics::Constants::MotionContactTolerance)
				{
					earliest = (std::min)(earliest, time);
					contacts.push_back({a, b, result, motion.rotation != Point{}});
				}
			};

			const auto staticStart = Clock::now();
			// Relative casts are unnecessary when all bodies have identical
			// linear motion and no angular motion. Static queries still run.
			const bool commonTranslation = std::all_of(states.begin(), states.end(), [&](const MotionState &state) {
				return state.velocity == states.front().velocity && state.angular == Point{};
			});
			sweeps.clear();
			for (std::size_t i = 0; i < states.size(); ++i)
			{
				auto &state = states[i];
				if (state.shapes.empty())
				{
					continue;
				}
				const auto motion = state.motion(remaining);
				auto bounds = ShapeCasting::motionBounds(state.shapes.front().bounds, motion);
				for (std::size_t shapeIndex = 0; shapeIndex < state.shapes.size(); ++shapeIndex)
				{
					const auto &source = state.shapes[shapeIndex];
					const auto swept = shapeIndex == 0 ? bounds : ShapeCasting::motionBounds(source.bounds, motion);
					if (shapeIndex != 0)
					{
						bounds = bounds.merged(swept);
					}
					if (motion.translation == Point{} && motion.rotation == Point{})
					{
						continue;
					}
					const auto *sourceCollider = source.participant.collider;
					auto filter = sourceCollider == nullptr ? Geometry::BVH::Filter{} : sourceCollider->_contactFilter;
					// Contact group filters are evaluated bilaterally by consider().
					// Always prune non-physical branches before collecting mesh surfaces.
					filter.groups = PhysicsComponent3D::PhysicsMask;
					query->query(swept, filter, [&](const Collider &candidate) {
						++_statistics.staticCandidates;
						if (moving.contains(candidate.owner()) || !_includes(candidate))
						{
							return true;
						}
						targets.clear();
						candidate._collectContactShapes(targets);
						for (const auto &target : targets)
						{
							if (swept.overlaps(target.bounds))
							{
								consider(i, Static, source, target, motion);
							}
						}
						return true;
					});
				}
				if (!commonTranslation)
				{
					sweeps.push_back({i, bounds});
				}
			}

			_statistics.staticQueryNs += elapsedNs(staticStart);
			const auto movingStart = Clock::now();
			std::sort(sweeps.begin(), sweeps.end(), [](const Sweep &a, const Sweep &b) {
				return a.bounds.minimum.x < b.bounds.minimum.x;
			});
			for (std::size_t i = 0; i < sweeps.size(); ++i)
			{
				for (std::size_t j = i + 1; j < sweeps.size() && sweeps[j].bounds.minimum.x <= sweeps[i].bounds.maximum.x; ++j)
				{
					++_statistics.movingPairCandidates;
					if (!sweeps[i].bounds.overlaps(sweeps[j].bounds))
					{
						continue;
					}
					const auto a = sweeps[i].index;
					const auto b = sweeps[j].index;
					const auto castPair = [&](std::size_t first, std::size_t second) {
						const auto &source = states[first];
						const auto &target = states[second];
						auto relative = source.motion(remaining);
						relative.translation -= scaled(target.velocity, remaining);
						if (relative.translation == Point{} && relative.rotation == Point{})
						{
							return;
						}
						for (const auto &shape : source.shapes)
						{
							const auto swept = ShapeCasting::motionBounds(shape.bounds, relative);
							for (const auto &obstacle : target.shapes)
							{
								if (swept.overlaps(obstacle.bounds))
								{
									consider(first, second, shape, obstacle, relative);
								}
							}
						}
					};
					// For two rotating bodies, cast each independently against the
					// other's current orientation, with relative linear motion.
					// This deliberately does not solve exact simultaneous rotation.
					if (states[a].angular != Point{} || states[b].angular == Point{})
					{
						castPair(a, b);
					}
					if (states[b].angular != Point{})
					{
						castPair(b, a);
					}
				}
			}

			_statistics.movingPairNs += elapsedNs(movingStart);
			const auto responseStart = Clock::now();
			double safeTime = earliest;
			for (const auto &contact : contacts)
			{
				if (contact.angular || !contact.result.normal || contact.result.status != ShapeCasting::Status::Impact)
				{
					continue;
				}
				const auto targetVelocity = contact.second == Static ? Point{} : states[contact.second].velocity;
				const auto relative = states[contact.first].velocity - targetVelocity;
				const double closing = -relative.dot(*contact.result.normal);
				const auto tangent = relative + scaled(*contact.result.normal, closing);
				const double closingTolerance = states[contact.first].component->_traversalEnabled() ? Physics::Constants::WalkableNormalTolerance * relative.length() : Physics::Constants::MotionContactTolerance;
				if (closing > closingTolerance && tangent.length() > Physics::Constants::MotionContactTolerance)
				{
					// Keep the next cast outside the numerical contact band so
					// tangential movement can reach other faces of the same mesh.
					const double clearance = 8 * Collision::Constants::ShapeCastImpactTolerance;
					safeTime = (std::min)(safeTime, (std::max)(0.0, earliest - clearance / (closing * remaining)));
				}
			}
			for (auto &state : states)
			{
				state.advance(remaining * safeTime, traversing || (!contacts.empty() && earliest < 1));
			}
			remaining *= 1 - earliest;
			traversalIndexValid = false;
			if (contacts.empty())
			{
				_statistics.advanceResponseNs += elapsedNs(responseStart);
				break;
			}

			bool changed = false;
			for (const auto &contact : contacts)
			{
				auto &a = states[contact.first];
				auto *b = contact.second == Static ? nullptr : &states[contact.second];
				if (a.stepVelocity || (b != nullptr && b->stepVelocity))
				{
					continue;
				}
				const auto oldA = a.velocity;
				const auto oldAngular = a.angular;
				const auto oldB = b == nullptr ? Point{} : b->velocity;
				// Rotation and translation are independent. If the angular
				// cast cannot supply a normal, first stop only the rotation
				// and retry the remaining linear motion on the next iteration.
				if (contact.angular)
				{
					a.angular = {};
				}
				// A real edge hit may have no unique response normal. A fully
				// certified stair trial is still allowed, but an unresolved
				// collision never becomes permission to move.
				if (!contact.angular && contact.result.hit() && (!contact.result.normal || !walkable(*contact.result.normal, a.component->maxSlopeAngle())) && tryStep(contact.first))
				{
					changed = true;
					continue;
				}
				if (!contact.result.normal)
				{
					if (!contact.angular)
					{
						a.velocity = {};
						if (b != nullptr)
						{
							b->velocity = {};
						}
					}
				}
				else
				{
					const auto n = *contact.result.normal;
					const auto relative = a.velocity - (b == nullptr ? Point{} : b->velocity);
					if (relative.dot(n) < -Physics::Constants::MotionContactTolerance)
					{
						const double towardA = a.velocity.dot(n);
						if (towardA < 0)
						{
							a.velocity -= scaled(n, towardA);
							if (a.component->_traversalEnabled() && !contact.angular)
							{
								if (walkable(n, a.component->maxSlopeAngle()) && oldA.y <= Physics::Constants::MotionContactTolerance)
								{
									const Point horizontal{oldA.x, 0, oldA.z};
									a.velocity = surfaceVelocity(horizontal, n, a.walking ? oldA.length() : horizontal.length());
								}
								else if (n.y > 0 && !walkable(n, a.component->maxSlopeAngle()) && a.velocity.y > 0 && oldA.y <= Physics::Constants::MotionContactTolerance)
								{
									const Point uphill = Point{0, 1, 0} - scaled(n, n.y);
									const double squared = uphill.dot(uphill);
									if (squared > Physics::Constants::MotionContactTolerance)
									{
										a.velocity -= scaled(uphill, a.velocity.dot(uphill) / squared);
									}
								}
							}
						}
						if (b != nullptr)
						{
							const double towardB = b->velocity.dot(n);
							if (towardB > 0)
							{
								b->velocity -= scaled(n, towardB);
							}
						}
					}
				}
				changed = changed || oldA != a.velocity || oldAngular != a.angular || (b != nullptr && oldB != b->velocity);
			}
			_statistics.advanceResponseNs += elapsedNs(responseStart);
			if (!changed)
			{
				// Do not advance the unverified remainder of this frame.
				break;
			}
		}

		traversalIndexValid = false;
		// Downward adherence is a certified position correction after ordinary
		// motion, not an extra velocity or a jump cancellation.
		for (std::size_t index = 0; index < states.size(); ++index)
		{
			auto &state = states[index];
			const Point moved = state.position - state.initialPosition;
			// Uphill tangent motion may pass a convex crest during this tick.
			// Recover only the elevation created by that tangent, not an
			// arbitrary additional fall distance or intentional jump.
			const double crestHeight = state.walking ? (std::max)(0.0, moved.y) : 0.0;
			const double height = (std::max)(static_cast<double>(state.component->stepHeight()), crestHeight);
			if (!state.walking || state.stepVelocity || height <= 0 || state.shapes.empty() || (moved.x == 0 && moved.z == 0))
			{
				continue;
			}
			// A plane exactly stepHeight below the feet must still be found
			// after rounding the committed world transform. The same contact
			// band applies to the eligibility query and the certified descent.
			const double snapRange = height + Collision::Constants::ContactTolerance;
			const Point down{0, -snapRange, 0};
			const auto landing = traversalCast(index, state.shapes, down, 0, MeshContact::SupportMode::Ground);
			if ((landing.status == ShapeCasting::Status::Impact || landing.status == ShapeCasting::Status::InitialContact) && landing.normal && walkable(*landing.normal, state.component->maxSlopeAngle()))
			{
				const auto descent = scaled(down, std::clamp(landing.time, 0.0, 1.0));
				if (descent.y < -Physics::Constants::MotionContactTolerance)
				{
					// Uphill tangent motion can lift a rounded mesh away
					// from a convex tread edge. Undoing only that rise is
					// crest recovery, not a step down: the certified landing
					// remains at or above the tick's starting elevation.
					const bool recoveringCrest = crestHeight > Physics::Constants::MotionContactTolerance && -descent.y <= crestHeight + Collision::Constants::ContactTolerance;
					if (!recoveringCrest)
					{
						// A rounded mesh can otherwise follow a nosing down
						// a drop larger than stepHeight. Require a real
						// landing plane for downward traversal. This query
						// never authorizes moving through the earlier hit.
						const auto fullLanding = traversalCast(index, state.shapes, down, 0, MeshContact::SupportMode::FullSupport);
						if ((fullLanding.status != ShapeCasting::Status::Impact && fullLanding.status != ShapeCasting::Status::InitialContact) || !fullLanding.normal || !walkable(*fullLanding.normal, state.component->maxSlopeAngle()))
						{
							continue;
						}
					}
					state.translate(descent);
					state.piecewise = true;
					++_statistics.snapCorrections;
				}
				state.velocity = surfaceVelocity(state.velocity, *landing.normal, state.velocity.length());
			}
		}
		const auto publicationStart = Clock::now();
		// Only now publish the predicted poses. Callbacks can remove components.
		for (auto &state : states)
		{
			if (state.lifetime.expired() || state.component->context() != engine() || state.component->owner() != state.entity)
			{
				continue;
			}
			if (state.piecewise)
			{
				const auto collect = [&](const auto &self, Entity &entity) -> void {
					for (const auto *collider : entity.getComponents<Collider>())
					{
						_piecewiseColliders.insert(collider->_contactId);
						if (!state.rotated && state.path.size() >= 2)
						{
							_piecewisePaths.emplace(collider->_contactId, state.path);
						}
					}
					for (auto *child : entity.children())
					{
						if (child != nullptr && child->getComponent<Transform3D>() != nullptr && !owners.contains(child))
						{
							self(self, *child);
						}
					}
				};
				collect(collect, *state.entity);
			}
			const Vector3 velocity(state.stepVelocity.value_or(state.velocity));
			const Vector3 angularVelocity(state.angular);
			if (state.component->velocity() != velocity)
			{
				state.component->setVelocity(velocity);
			}
			if (state.component->angularVelocity() != angularVelocity)
			{
				state.component->setAngularVelocity(angularVelocity);
			}
			auto &transform = state.entity->transform();
			const auto *parent = parentTransform(*state.entity);
			if (parent == nullptr)
			{
				// Translation-only motion must not renormalize an unchanged
				// orientation or publish an artificial rotation edition.
				if (transform.rotation() == state.orientation)
				{
					transform.place(Vector3(state.position));
				}
				else
				{
					transform.setPose(Vector3(state.position), state.orientation);
				}
			}
			else
			{
				const auto local = parent->inverseModelMatrix() * Vector4{static_cast<float>(state.position.x), static_cast<float>(state.position.y), static_cast<float>(state.position.z), 1};
				transform.setPose({local.x, local.y, local.z}, parent->rotation(ReferenceFrame::World).inversed() * state.orientation);
			}
		}
		_statistics.publicationNs = elapsedNs(publicationStart);
	}
}
