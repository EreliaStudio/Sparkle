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

		constexpr double ContactEpsilon = 1e-8;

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
			const double tolerance = squared * 1e-5;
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

		[[nodiscard]] ShapeCasting::Motion motion(double dt) const
		{
			return {scaled(velocity, dt), scaled(angular, dt), position};
		}

		void advance(double dt)
		{
			if (dt == 0 || (velocity == Point{} && angular == Point{}))
			{
				return;
			}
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
		std::unordered_set<const Entity *> owners;
		std::unordered_set<const Entity *> moving;
		auto addState = [&](PhysicsComponent3D &component) {
			auto *entity = component.owner();
			auto &transform = entity->transform();
			states.push_back({&component, component._lifetime, entity, Point(transform.position(ReferenceFrame::World)), transform.rotation(ReferenceFrame::World), Point(component.velocity()), Point(component.angularVelocity()), {}, transformDepth(*entity)});
			owners.insert(entity);
		};
		for (auto *component : found->second)
		{
			if (component->isEffectivelyActive() && component->owner() != nullptr)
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
					if (collider->isEffectivelyActive() && collider->hasGeometry())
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
		const bool hierarchical = std::any_of(states.begin(), states.end(), [](const MotionState &state) {
			return state.depth != 0;
		});
		if (hierarchical)
		{
			std::stable_sort(states.begin(), states.end(), [](const MotionState &a, const MotionState &b) {
				return a.depth < b.depth;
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
				if ((result.status == ShapeCasting::Status::InitialContact || result.status == ShapeCasting::Status::InitialOverlap) && motion.rotation == Point{} && result.normal && motion.translation.dot(*result.normal) >= -ContactEpsilon)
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
					contacts.push_back({a, b, result, motion.rotation != Point{}});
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
				if (state.shapes.empty())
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
						if (moving.contains(candidate.owner()))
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
				// Rotation and translation are independent. If the angular
				// cast cannot supply a normal, first stop only the rotation
				// and retry the remaining linear motion on the next iteration.
				if (contact.angular)
				{
					a.angular = {};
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
					if (relative.dot(n) < -ContactEpsilon)
					{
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
			auto &transform = state.entity->transform();
			const auto *parent = parentTransform(*state.entity);
			if (parent == nullptr)
			{
				transform.setPose(Vector3(state.position), state.orientation);
			}
			else
			{
				const auto local = parent->inverseModelMatrix() * Vector4{static_cast<float>(state.position.x), static_cast<float>(state.position.y), static_cast<float>(state.position.z), 1};
				transform.setPose({local.x, local.y, local.z}, parent->rotation(ReferenceFrame::World).inversed() * state.orientation);
			}
		}
	}
}
