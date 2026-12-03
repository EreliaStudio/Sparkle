#include "engine/physics_system3d.hpp"

#include "collision/collider.hpp"
#include "core/context/update_context.hpp"
#include "engine/engine_headless.hpp"
#include "engine/physics_component3d.hpp"
#include "engine/transform3d.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

namespace spk
{
	namespace
	{
		using Point = ShapeCasting::Point;

		Point scaled(const Point &value, double factor)
		{
			return value * Point{factor, factor, factor};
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

		bool trigger(const Entity *entity)
		{
			const auto *physics = entity == nullptr ? nullptr : entity->getComponent<PhysicsComponent3D>();
			return physics != nullptr && physics->isEffectivelyActive() && physics->isTrigger();
		}

		constexpr double ContactEpsilon = 1e-8;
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
		bool isTrigger;

		[[nodiscard]] ShapeCasting::Motion motion(double dt) const
		{
			return {scaled(velocity, dt), scaled(angular, dt), position};
		}

		void advance(double dt)
		{
			const auto step = motion(dt);
			for (auto &shape : shapes)
			{
				shape.transform = ShapeCasting::transformAt(shape.transform, step, 1);
				shape.bounds = shape.shape ? ShapeCasting::bounds(*shape.shape, shape.transform) : ShapeCasting::motionBounds(shape.bounds, step);
			}
			position += step.translation;
			orientation = (rotationDelta(step.rotation) * orientation).normalized();
		}
	};

	PhysicsSystem3D::PhysicsSystem3D() :
		System("Physics system 3D")
	{
	}

	const PhysicsSystem3D::Statistics &PhysicsSystem3D::statistics() const noexcept
	{
		return _statistics;
	}

	void PhysicsSystem3D::_updateState(UpdateContext &context)
	{
		_statistics = {};
		const double dt = std::chrono::duration<double>(context.deltaTime).count();
		if (engine() == nullptr || dt <= 0)
		{
			return;
		}
		const auto &active = PhysicsComponent3D::_active();
		const auto found = active.find(engine());
		if (found == active.end())
		{
			return;
		}

		std::vector<MotionState> states;
		std::unordered_set<const Entity *> moving;
		for (auto *component : found->second)
		{
			if (!component->isEffectivelyActive() || component->owner() == nullptr)
			{
				continue;
			}
			auto *entity = component->owner();
			// Hierarchical rigid motion requires propagating the predicted pose
			// to descendants. Reject it explicitly until that path is supported.
			if ((entity->parent() != nullptr && entity->parent()->getComponent<Transform3D>() != nullptr) || !entity->children().empty())
			{
				throw std::logic_error("Physics motion currently requires a leaf entity without a parent Transform3D");
			}
			auto &transform = entity->transform();
			MotionState state{component, component->_lifetime, entity, Point(transform.position()), transform.rotation(), Point(component->velocity()), Point(component->angularVelocity()), {}, component->isTrigger()};
			for (const auto *collider : entity->getComponents<Collider>())
			{
				if (collider->isEffectivelyActive() && collider->hasGeometry())
				{
					collider->_collectContactShapes(state.shapes);
				}
			}
			states.push_back(std::move(state));
			moving.insert(entity);
		}
		_statistics.activeBodies = states.size();
		if (states.empty())
		{
			return;
		}

		const auto query = services(engine())->colliders;
		struct Contact
		{
			std::size_t first;
			std::size_t second;
			ShapeCasting::Result result;
		};
		constexpr auto Static = (std::numeric_limits<std::size_t>::max)();
		double remaining = dt;
		for (std::size_t iteration = 0; remaining > 0 && iteration < 32; ++iteration)
		{
			++_statistics.iterations;
			double earliest = 1;
			std::vector<Contact> contacts;
			auto consider = [&](std::size_t a, std::size_t b, const Collider::ContactShape &source, const Collider::ContactShape &target, const ShapeCasting::Motion &motion) {
				++_statistics.casts;
				auto result = source.shape && target.shape ? ShapeCasting::castMotion(*source.shape, source.transform, *target.shape, target.transform, motion) : ShapeCasting::Result{.status = ShapeCasting::Status::Unsupported};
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
				if (result.status == ShapeCasting::Status::InitialContact && motion.rotation == Point{} && result.normal && motion.translation.dot(*result.normal) >= -ContactEpsilon)
				{
					return;
				}
				const double time = std::clamp(result.time, 0.0, 1.0);
				if (time < earliest - ContactEpsilon)
				{
					earliest = time;
					contacts.clear();
				}
				if (time <= earliest + ContactEpsilon)
				{
					earliest = (std::min)(earliest, time);
					contacts.push_back({a, b, result});
				}
			};

			struct Sweep
			{
				std::size_t index;
				Geometry::AxisAlignedBox bounds;
			};
			std::vector<Sweep> sweeps;
			for (std::size_t i = 0; i < states.size(); ++i)
			{
				auto &state = states[i];
				if (state.isTrigger || state.shapes.empty())
				{
					continue;
				}
				const auto motion = state.motion(remaining);
				auto bounds = ShapeCasting::motionBounds(state.shapes.front().bounds, motion);
				for (const auto &source : state.shapes)
				{
					const auto swept = ShapeCasting::motionBounds(source.bounds, motion);
					bounds = bounds.merged(swept);
					if (motion.translation == Point{} && motion.rotation == Point{})
					{
						continue;
					}
					query->query(swept, [&](const Collider &candidate) {
						if (moving.contains(candidate.owner()) || trigger(candidate.owner()))
						{
							return true;
						}
						std::vector<Collider::ContactShape> targets;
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
				sweeps.push_back({i, bounds});
			}

			std::sort(sweeps.begin(), sweeps.end(), [](const Sweep &a, const Sweep &b) {
				return a.bounds.minimum.x < b.bounds.minimum.x;
			});
			for (std::size_t i = 0; i < sweeps.size(); ++i)
			{
				for (std::size_t j = i + 1; j < sweeps.size() && sweeps[j].bounds.minimum.x <= sweeps[i].bounds.maximum.x; ++j)
				{
					if (!sweeps[i].bounds.overlaps(sweeps[j].bounds))
					{
						continue;
					}
					auto a = sweeps[i].index;
					auto b = sweeps[j].index;
					if (states[b].angular != Point{})
					{
						std::swap(a, b);
					}
					auto &source = states[a];
					auto &target = states[b];
					if (target.angular != Point{})
					{
						throw std::logic_error("Continuous collision between two rotating bodies is not implemented yet");
					}
					auto relative = source.motion(remaining);
					relative.translation -= scaled(target.velocity, remaining);
					if (relative.translation == Point{} && relative.rotation == Point{})
					{
						continue;
					}
					for (const auto &shape : source.shapes)
					{
						const auto swept = ShapeCasting::motionBounds(shape.bounds, relative);
						for (const auto &obstacle : target.shapes)
						{
							if (swept.overlaps(obstacle.bounds))
							{
								consider(a, b, shape, obstacle, relative);
							}
						}
					}
				}
			}

			for (auto &state : states)
			{
				state.advance(remaining * earliest);
			}
			remaining *= 1 - earliest;
			if (contacts.empty())
			{
				break;
			}

			bool changed = false;
			for (const auto &contact : contacts)
			{
				auto &a = states[contact.first];
				auto *b = contact.second == Static ? nullptr : &states[contact.second];
				const auto oldA = a.velocity;
				const auto oldAngular = a.angular;
				const auto oldB = b == nullptr ? Point{} : b->velocity;
				if (!contact.result.normal || contact.result.status == ShapeCasting::Status::InitialOverlap)
				{
					a.velocity = {};
					a.angular = {};
					if (b != nullptr)
					{
						b->velocity = {};
					}
				}
				else
				{
					const auto n = *contact.result.normal;
					// Stop angular motion at the contact. No impulses, bounce or friction.
					a.angular = {};
					const double towardA = a.velocity.dot(n);
					if (towardA < 0)
					{
						a.velocity -= scaled(n, towardA);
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
				changed = changed || oldA != a.velocity || oldAngular != a.angular || (b != nullptr && oldB != b->velocity);
			}
			if (!changed)
			{
				// Do not advance the unverified remainder of this frame.
				break;
			}
		}

		// Only now publish the predicted poses. Callbacks can remove components.
		for (auto &state : states)
		{
			if (state.lifetime.expired() || state.component->context() != engine() || state.component->owner() != state.entity)
			{
				continue;
			}
			state.component->setVelocity(Vector3(state.velocity));
			state.component->setAngularVelocity(Vector3(state.angular));
			state.entity->transform().setPose(Vector3(state.position), state.orientation);
		}
	}
}
