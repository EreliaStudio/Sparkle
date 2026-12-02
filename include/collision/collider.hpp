#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "collision/collision_geometry.hpp"
#include "design_pattern/contract_provider.hpp"
#include "engine/component3d.hpp"
#include "engine/entity.hpp"
#include "engine/transform3d.hpp"
#include "geometry/detail/bvh.hpp"

namespace spk
{
	class Collider;

	struct CollisionFilter
	{
		std::optional<CategoryMask> layers;
		std::optional<CategoryMask> tags;
	};

	// IDs and names are snapshots, valid even after an element is detached.
	// Collider pointers are borrowed for the duration of a callback only;
	// a destroyed participant has a null collider pointer.
	struct CollisionParticipant
	{
		const Collider *collider = nullptr;
		std::uint64_t colliderId = 0;
		std::uint64_t elementId = 0;
		std::string elementName;
		std::size_t geometryIndex = 0;
	};

	struct AABBHit
	{
		CollisionParticipant self;
		CollisionParticipant other;
	};

	// Intersection only; manifold, normal and penetration are not yet computed.
	using CollisionHit = AABBHit;

	class Collider : public Component3D,
					 private Geometry::Detail::BVH::Leaf
	{
	private:
		friend class EngineHeadless;

	public:
		using OnEditionContractProvider = ContractProvider<const Collider &>;
		using OnEditionCallback = OnEditionContractProvider::callback_type;
		using OnEditionContract = OnEditionContractProvider::Contract;

		using ContactProvider = ContractProvider<const AABBHit &>;
		using ContactContract = ContactProvider::Contract;
		using ContactCallback = ContactProvider::callback_type;

		class ElementContacts
		{
		private:
			Collider &_collider;
			std::uint64_t _elementId;

		public:
			ElementContacts(Collider &collider, std::uint64_t elementId) :
				_collider(collider),
				_elementId(elementId)
			{
			}

			[[nodiscard]] ContactContract subscribeToAABBEnter(ContactCallback callback);
			[[nodiscard]] ContactContract subscribeToAABBExit(ContactCallback callback);
			[[nodiscard]] ContactContract subscribeToCollisionEnter(ContactCallback callback);
			[[nodiscard]] ContactContract subscribeToCollisionExit(ContactCallback callback);
		};

	protected:
		struct ContactShape
		{
			CollisionParticipant participant;
			Geometry::AxisAlignedBox bounds;
			std::optional<CollisionGeometry::Shape> shape;
			Matrix4x4 transform = Matrix4x4::identity();
		};

		// Custom colliders may expose bounds only. No exact event is emitted
		// unless both participants provide a supported convex shape.
		virtual void _collectContactShapes(std::vector<ContactShape> &shapes) const;
		[[nodiscard]] CollisionParticipant _participant(std::uint64_t elementId = 0, std::string elementName = {}, std::size_t geometryIndex = 0) const;

	private:
		enum class ContactEvent
		{
			AABBEnter,
			AABBExit,
			CollisionEnter,
			CollisionExit
		};
		struct Contact
		{
			AABBHit hit;
			std::weak_ptr<int> otherLifetime;
			bool exact = false;
		};
		using ContactKey = std::tuple<std::uint64_t, std::uint64_t, std::size_t, std::uint64_t, std::size_t>;
		using Contacts = std::map<ContactKey, Contact>;

		inline static std::atomic_uint64_t _nextContactId{1};
		const std::uint64_t _contactId = _nextContactId.fetch_add(1, std::memory_order_relaxed);
		std::shared_ptr<int> _contactLifetime = std::make_shared<int>(0);
		Contacts _contacts;
		CollisionFilter _contactFilter;
		ContactProvider _aabbEnter, _aabbExit, _collisionEnter, _collisionExit;
		ActivableTrait::ActivationContract _activationContract;
		ActivableTrait::DeactivationContract _deactivationContract;
		std::vector<ActivableTrait::ActivationContract> _ancestorActivation;
		std::vector<ActivableTrait::DeactivationContract> _ancestorDeactivation;
		std::vector<Entity::OnParentEditionContract> _ancestorParent;

		static ContactKey _contactKey(const AABBHit &hit);
		struct PendingEvent
		{
			Collider *recipient;
			std::weak_ptr<int> recipientLifetime;
			ContactEvent event;
			Contact contact;
		};
		struct Dispatch;
		static Dispatch &_dispatch();
		static void _flushContactEvents();
		void _queueContactEvent(ContactEvent event, const Contact &contact);
		void _replaceContacts(Contacts next);
		void _refreshContacts();
		void _watchActivation();
		void _clearContacts();

		using Geometry::Detail::BVH::Leaf::detachFromBVH;
		using Geometry::Detail::BVH::Leaf::refreshBoundingBox;
		using Geometry::Detail::BVH::Leaf::refreshCategoryMasks;

		mutable std::optional<Geometry::AxisAlignedBox> _boundingBox;
		OnEditionContractProvider _onEditionContractProvider;
		Transform3D::OnEditionContract _transformEditionContract;
		Entity::OnCategoryEditionContract _categoryEditionContract;
		LifeCycle::DestructionContract _ownerDestructionContract;
		OnContextEditionContract _contextEditionContract;

		void _onContextEdition(EngineHeadless *oldContext, EngineHeadless *newContext);
		void _onOwnerDestruction();

	protected:
		explicit Collider(const std::string &name = "Unnamed collider");

		[[nodiscard]] CategoryMask getLayerMask() const noexcept override final;
		[[nodiscard]] CategoryMask getTagMask() const noexcept override final;

		// Concrete shapes supply world-space bounds; the base caches them.
		[[nodiscard]] virtual Geometry::AxisAlignedBox _computeBoundingBox() const = 0;

		// Call after committing a valid shape edition. The index is updated
		// before this collider's subscribers are notified.
		void _notifyEdition();

	public:
		~Collider() override;

		void attach(Entity *owner) override final;

		// Empty geometry has no world bounds and is not indexed.
		[[nodiscard]] virtual bool hasGeometry() const noexcept;
		[[nodiscard]] const Geometry::AxisAlignedBox &boundingBox() const override final;

		using Geometry::Detail::BVH::Leaf::layerMask;
		using Geometry::Detail::BVH::Leaf::tagMask;

		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionCallback callback);

		// Optional bilateral category filter. Unset dimensions accept all.
		void setContactFilter(CollisionFilter filter);
		[[nodiscard]] std::size_t aabbContactCount() const noexcept;
		[[nodiscard]] std::size_t collisionContactCount() const noexcept;
		[[nodiscard]] ContactContract subscribeToAABBEnter(ContactCallback callback);
		[[nodiscard]] ContactContract subscribeToAABBExit(ContactCallback callback);
		[[nodiscard]] ContactContract subscribeToCollisionEnter(ContactCallback callback);
		[[nodiscard]] ContactContract subscribeToCollisionExit(ContactCallback callback);
	};
}
