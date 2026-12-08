#pragma once

#include "container/named_mask.hpp"
#include "engine/component3d.hpp"
#include "math/vector3.hpp"

#include <memory>
#include <unordered_map>
#include <unordered_set>

namespace spk
{
	class PhysicsSystem3D;

	// World-space linear velocity (units/s) and angular velocity (radians/s).
	// Angular velocity is an axis-angle vector, not Euler angles or momentum.
	class PhysicsComponent3D final : public Component3D
	{
		friend class PhysicsSystem3D;

	public:
		// Collider membership is opt-in, including for static obstacles.
		inline static const CategoryMask PhysicsMask = NamedMaskRegistry::groups().registerName("Physics");

		enum class CollisionMode
		{
			Physics
		};

	private:
		using ActiveSet = std::unordered_set<PhysicsComponent3D *>;
		static std::unordered_map<EngineHeadless *, ActiveSet> &_active();
		Vector3 _velocity{};
		Vector3 _angularVelocity{};
		CollisionMode _collisionMode = CollisionMode::Physics;
		EngineHeadless *_registered = nullptr;
		OnContextEditionContract _contextContract;
		std::shared_ptr<int> _lifetime = std::make_shared<int>(0);

		void _refreshRegistration();
		void _unregister() noexcept;

	public:
		explicit PhysicsComponent3D(const std::string &name = "Physics component");
		~PhysicsComponent3D() override;

		void attach(Entity *owner) override;
		void setVelocity(const Vector3 &velocity);
		void setAngularVelocity(const Vector3 &velocity);
		void setCollisionMode(CollisionMode mode);
		[[nodiscard]] const Vector3 &velocity() const noexcept;
		[[nodiscard]] const Vector3 &angularVelocity() const noexcept;
		[[nodiscard]] CollisionMode collisionMode() const noexcept;
		[[nodiscard]] bool hasMotion() const noexcept;
	};
}
