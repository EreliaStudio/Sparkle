#include "engine/physics/physics_component3d.hpp"

#include "engine/collision/collider.hpp"
#include "engine/transform3d.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace spk
{
	namespace
	{
		void validateVelocity(const Vector3 &value)
		{
			if (!std::isfinite(value.x) || !std::isfinite(value.y) || !std::isfinite(value.z))
			{
				throw std::invalid_argument("Physics velocity must be finite");
			}
		}
	}

	std::unordered_map<EngineHeadless *, PhysicsComponent3D::ActiveSet> &PhysicsComponent3D::_active()
	{
		static std::unordered_map<EngineHeadless *, ActiveSet> active;
		return active;
	}

	PhysicsComponent3D::PhysicsComponent3D(const std::string &name) :
		Component3D(name)
	{
		_contextContract = subscribeToContextEdition([this](EngineHeadless *const &, EngineHeadless *const &) {
			const std::weak_ptr<int> lifetime = _lifetime;
			_clearGrounding();
			if (!lifetime.expired())
			{
				_refreshRegistration();
			}
		});
	}

	PhysicsComponent3D::~PhysicsComponent3D()
	{
		if (const auto *support = _grounded.support())
		{
			const_cast<Collider *>(support)->_supportedObjects.erase(this);
		}
		_unregister();
	}

	void PhysicsComponent3D::attach(Entity *entity)
	{
		if (entity != nullptr)
		{
			const auto *existing = entity->getComponent<PhysicsComponent3D>();
			if (existing != nullptr && existing != this)
			{
				throw std::logic_error("An entity can only own one PhysicsComponent3D");
			}
		}
		_groundTransformEdition.resign();
		const std::weak_ptr<int> lifetime = _lifetime;
		_clearGrounding();
		if (lifetime.expired())
		{
			return;
		}
		Component3D::attach(entity);
		if (lifetime.expired())
		{
			return;
		}
		if (owner() != nullptr)
		{
			_groundTransformEdition = owner()->transform().subscribeToEdition([this](const Transform3D &) {
				_groundDirty = true;
			});
		}
		_refreshRegistration();
	}

	void PhysicsComponent3D::_unregister() noexcept
	{
		if (_registered != nullptr)
		{
			auto &active = _active();
			const auto it = active.find(_registered);
			if (it != active.end())
			{
				it->second.erase(this);
				if (it->second.empty())
				{
					active.erase(it);
				}
			}
			_registered = nullptr;
		}
	}

	void PhysicsComponent3D::_refreshRegistration()
	{
		auto *desired = (hasMotion() || _traversalEnabled() || _grounded._support != nullptr) && owner() != nullptr ? context() : nullptr;
		if (_registered != desired)
		{
			_unregister();
			if (desired != nullptr)
			{
				_active()[desired].insert(this);
				_registered = desired;
			}
		}
	}

	void PhysicsComponent3D::setVelocity(const Vector3 &value)
	{
		validateVelocity(value);
		_groundDirty = _groundDirty || _velocity != value;
		_velocity = value;
		_refreshRegistration();
	}

	void PhysicsComponent3D::setAngularVelocity(const Vector3 &value)
	{
		validateVelocity(value);
		_groundDirty = _groundDirty || _angularVelocity != value;
		_angularVelocity = value;
		_refreshRegistration();
	}

	void PhysicsComponent3D::addVelocity(const Vector3 &value)
	{
		setVelocity(_velocity + value);
	}

	void PhysicsComponent3D::addAngularVelocity(const Vector3 &value)
	{
		setAngularVelocity(_angularVelocity + value);
	}

	void PhysicsComponent3D::setGravityEnabled(bool enabled)
	{
		_gravityEnabled = enabled;
		_groundDirty = true;
		_refreshRegistration();
	}

	bool PhysicsComponent3D::isGravityEnabled() const noexcept
	{
		return _gravityEnabled;
	}

	void PhysicsComponent3D::setMaxSlopeAngle(float degrees)
	{
		if (!std::isfinite(degrees) || degrees < 0 || degrees >= 90)
		{
			throw std::invalid_argument("Maximum slope angle must be in [0, 90) degrees");
		}
		_maxSlopeAngle = degrees;
		_groundDirty = true;
	}

	float PhysicsComponent3D::maxSlopeAngle() const noexcept
	{
		return _maxSlopeAngle;
	}

	void PhysicsComponent3D::setStepHeight(float height)
	{
		if (!std::isfinite(height) || height < 0)
		{
			throw std::invalid_argument("Step height must be finite and nonnegative");
		}
		_stepHeight = height;
		_groundDirty = true;
		_refreshRegistration();
	}

	float PhysicsComponent3D::stepHeight() const noexcept
	{
		return _stepHeight;
	}

	bool PhysicsComponent3D::_traversalEnabled() const noexcept
	{
		return _gravityEnabled || _stepHeight > 0;
	}

	void PhysicsComponent3D::_clearGrounding()
	{
		const bool hadSupport = _grounded._support != nullptr;
		const auto *previous = _grounded.support();
		if (previous != nullptr)
		{
			const_cast<Collider *>(previous)->_supportedObjects.erase(this);
		}
		_grounded._support = nullptr;
		_grounded._supportLifetime.reset();
		_grounded._normal = {};
		_supportEdition.resign();
		_groundShapeEditions.clear();
		_groundDirty = true;
		if (hadSupport)
		{
			_grounded._onUngrounded.triggerAll(previous);
		}
	}

	void PhysicsComponent3D::_setGroundSupport(const Collider &support, const Vector3 &normal)
	{
		if (_grounded.support() == &support)
		{
			_grounded._normal = normal;
			return;
		}

		auto &collider = const_cast<Collider &>(support);
		auto edition = collider.subscribeToEdition([this](const Collider &) {
			_groundDirty = true;
		});
		collider._supportedObjects.insert(this);
		_grounded._support = &support;
		_grounded._supportLifetime = collider._contactLifetime;
		_grounded._normal = normal;
		_supportEdition = std::move(edition);
		_groundDirty = false;
		_grounded._onGrounded.triggerAll(&support);
	}

	const Vector3 &PhysicsComponent3D::velocity() const noexcept
	{
		return _velocity;
	}

	const Vector3 &PhysicsComponent3D::angularVelocity() const noexcept
	{
		return _angularVelocity;
	}

	bool PhysicsComponent3D::hasMotion() const noexcept
	{
		return _velocity != Vector3{} || _angularVelocity != Vector3{};
	}
}
