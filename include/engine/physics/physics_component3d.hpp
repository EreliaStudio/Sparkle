#pragma once

#include "core/base/contract_provider.hpp"
#include "core/container/named_mask.hpp"
#include "core/math/vector3.hpp"
#include "engine/ecs3d/component3d.hpp"

#include <memory>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace spk
{
	class Collider;
	class PhysicsSystem3D;
	class Transform3D;

	// World-space linear velocity (units/s) and angular velocity (radians/s).
	// Angular velocity is an axis-angle vector, not Euler angles or momentum.
	class PhysicsComponent3D final : public Component3D
	{
		friend class PhysicsSystem3D;

	public:
		// Collider membership is opt-in, including for static obstacles.
		inline static const CategoryMask PhysicsMask = NamedMaskRegistry::groups().registerName("Physics");

		class Grounded
		{
			friend class PhysicsComponent3D;

		private:
			const Collider *_support = nullptr;
			std::weak_ptr<int> _supportLifetime;
			Vector3 _normal{};
			ContractProvider<const Collider *> _onGrounded;
			ContractProvider<const Collider *> _onUngrounded;

		public:
			[[nodiscard]] bool active() const noexcept
			{
				return support() != nullptr;
			}
			[[nodiscard]] const Collider *support() const noexcept
			{
				return _supportLifetime.expired() ? nullptr : _support;
			}
			[[nodiscard]] Vector3 normal() const noexcept
			{
				return active() ? _normal : Vector3{};
			}
			[[nodiscard]] ContractProvider<const Collider *> &OnGrounded() noexcept
			{
				return _onGrounded;
			}
			[[nodiscard]] ContractProvider<const Collider *> &OnUngrounded() noexcept
			{
				return _onUngrounded;
			}
		};

	private:
		using ActiveSet = std::unordered_set<PhysicsComponent3D *>;
		static std::unordered_map<Simulation *, ActiveSet> &_active();
		Vector3 _velocity{};
		Vector3 _angularVelocity{};
		bool _gravityEnabled = false;
		float _maxSlopeAngle = 50.0f;
		float _stepHeight = 0.0f;
		Grounded _grounded;
		bool _groundDirty = true;
		bool _groundProbeAfterMotion = false;
		ContractProvider<const Collider &>::Contract _supportEdition;
		ContractProvider<const Transform3D &>::Contract _groundTransformEdition;
		struct GroundSource
		{
			const Collider *collider;
			std::weak_ptr<int> lifetime;
			ContractProvider<const Collider &>::Contract edition;
		};
		std::vector<GroundSource> _groundShapeEditions;
		Simulation *_registered = nullptr;
		OnContextEditionContract _contextContract;
		std::shared_ptr<int> _lifetime = std::make_shared<int>(0);

		void _refreshRegistration();
		void _unregister() noexcept;
		void _clearGrounding();
		void _setGroundSupport(const Collider &support, const Vector3 &normal);
		void _updateGroundSources(std::span<const Collider *const> sources);
		void _applyGrounding(
			const Collider *support,
			const Vector3 &normal,
			std::span<const Collider *const> sources,
			const Simulation *expectedContext);
		[[nodiscard]] bool _needsGroundProbe(bool beforeMotion, const Simulation *expectedContext) const noexcept;
		void _markGroundProbeAfterMotion(bool beforeMotion) noexcept;
		[[nodiscard]] bool _hasGroundSupport() const noexcept;
		[[nodiscard]] bool _hasInvalidGroundSource(const Simulation *expectedContext) const noexcept;
		[[nodiscard]] static bool _isGroundCollider(const Collider &collider) noexcept;
		[[nodiscard]] bool _traversalEnabled() const noexcept;

	public:
		explicit PhysicsComponent3D(const std::string &name = "Physics component");
		~PhysicsComponent3D() override;

		void attach(Entity *owner) override;
		void setVelocity(const Vector3 &velocity);
		void setAngularVelocity(const Vector3 &velocity);
		void addVelocity(const Vector3 &velocity);
		void addAngularVelocity(const Vector3 &velocity);
		void setGravityEnabled(bool enabled);
		[[nodiscard]] bool isGravityEnabled() const noexcept;
		void setMaxSlopeAngle(float degrees);
		[[nodiscard]] float maxSlopeAngle() const noexcept;
		void setStepHeight(float height);
		[[nodiscard]] float stepHeight() const noexcept;
		[[nodiscard]] Grounded &grounded() noexcept
		{
			return _grounded;
		}
		[[nodiscard]] const Grounded &grounded() const noexcept
		{
			return _grounded;
		}
		[[nodiscard]] bool isGrounded() const noexcept
		{
			return _grounded.active();
		}
		[[nodiscard]] const Vector3 &velocity() const noexcept;
		[[nodiscard]] const Vector3 &angularVelocity() const noexcept;
		[[nodiscard]] bool hasMotion() const noexcept;
	};
}
