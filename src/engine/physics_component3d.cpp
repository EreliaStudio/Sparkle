#include "engine/physics_component3d.hpp"

#include <cmath>
#include <stdexcept>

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
			_refreshRegistration();
		});
	}

	PhysicsComponent3D::~PhysicsComponent3D()
	{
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
		Component3D::attach(entity);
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
		auto *desired = hasMotion() && owner() != nullptr ? context() : nullptr;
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
		_velocity = value;
		_refreshRegistration();
	}

	void PhysicsComponent3D::setAngularVelocity(const Vector3 &value)
	{
		validateVelocity(value);
		_angularVelocity = value;
		_refreshRegistration();
	}

	void PhysicsComponent3D::setCollisionMode(CollisionMode mode)
	{
		if (mode != CollisionMode::Physics)
		{
			throw std::invalid_argument("Unsupported collision mode");
		}
		_collisionMode = mode;
	}

	const Vector3 &PhysicsComponent3D::velocity() const noexcept
	{
		return _velocity;
	}

	const Vector3 &PhysicsComponent3D::angularVelocity() const noexcept
	{
		return _angularVelocity;
	}

	PhysicsComponent3D::CollisionMode PhysicsComponent3D::collisionMode() const noexcept
	{
		return _collisionMode;
	}

	bool PhysicsComponent3D::hasMotion() const noexcept
	{
		return _velocity != Vector3{} || _angularVelocity != Vector3{};
	}
}
