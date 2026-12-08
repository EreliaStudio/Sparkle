#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "collision/channel.hpp"
#include "design_pattern/contract_provider.hpp"
#include "engine/component3d.hpp"
#include "engine/entity.hpp"
#include "engine/transform3d.hpp"
#include "geometry/bvh.hpp"
#include "geometry/geometric_mesh.hpp"

namespace spk
{
	class Collider;
	class EngineHeadless;
	class RaycastService;
	class IntersectionService;
	class ShapeCastService;

	class Collider : public Component3D,
					 public Geometry::BVH::Leaf
	{
	public:
		using GroupMask = CategoryMask;
		using Group = GroupMask;
		using Filter = Geometry::BVH::Filter;
		using OnEditionContractProvider = ContractProvider<const Collider &>;
		using OnEditionCallback = OnEditionContractProvider::callback_type;
		using OnEditionContract = OnEditionContractProvider::Contract;

		using ContactProvider = ContractProvider<const CollisionHit &>;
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

			[[nodiscard]] Collision::Channel::Selection OnAABBIntersect()
			{
				return {_collider.OnAABBIntersect(), _elementId};
			}
			[[nodiscard]] Collision::Channel::Selection OnContact()
			{
				return {_collider.OnContact(), _elementId};
			}
			[[nodiscard]] Collision::Channel::Selection OnPenetration()
			{
				return {_collider.OnPenetration(), _elementId};
			}
		};

	protected:
		struct ContactShape
		{
			CollisionParticipant participant;
			Geometry::AxisAlignedBox bounds;
			std::optional<Geometry::Mesh> shape;
			Matrix4x4 transform = Matrix4x4::identity();
		};

		// Bounds-only leaves may omit the mesh. Exact queries use triangle surfaces.
		virtual void _collectContactShapes(std::vector<ContactShape> &shapes) const;
		[[nodiscard]] CollisionParticipant _participant(std::uint64_t elementId = 0, std::string elementName = {}, std::size_t geometryIndex = 0) const;

	private:
		friend class EngineHeadless;
		friend class RaycastService;
		friend class IntersectionService;
		friend class ShapeCastService;
		friend class ShapeCastRenderer;
		friend class PhysicsSystem3D;
		friend class ColliderRenderer;

		enum class ContactEvent
		{
			Entry,
			Exit,
			AABBEnter,
			AABBExit,
			ContactEnter,
			ContactExit,
			PenetrationEnter,
			PenetrationExit
		};
		enum class Classification
		{
			None,
			Contact,
			Penetration,
			Unclassified
		};
		struct Contact
		{
			AABBHit hit;
			std::weak_ptr<int> otherLifetime;
			Classification classification = Classification::None;
			std::optional<std::pair<std::size_t, std::size_t>> meshHint{};
			bool surfaceSeparationChecked = false;
		};
		using ContactKey = std::tuple<std::uint64_t, std::uint64_t, std::size_t, std::uint64_t, std::size_t>;
		using Contacts = std::map<ContactKey, Contact>;

		inline static std::atomic_uint64_t _nextContactId{1};
		const std::uint64_t _contactId = _nextContactId.fetch_add(1, std::memory_order_relaxed);
		std::uint64_t _shapeRevision = 0;
		std::shared_ptr<int> _contactLifetime = std::make_shared<int>(0);
		Contacts _contacts;
		Geometry::BVH::Filter _contactFilter;
		GroupMask _groups;
		Collision::Channel _aabbChannel, _contactChannel, _penetrationChannel;
		ContactProvider _entry, _exit;
		bool _isTrigger = false;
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
		static void _beginContactBatch();
		static void _endContactBatch();
		static void _flushContactEvents();
		void _queueContactEvent(ContactEvent event, const Contact &contact);
		using ContactCandidates = std::vector<std::pair<ContactKey, Contact>>;
		void _replaceContacts(ContactCandidates &&next);
		void _refreshContacts();
		[[nodiscard]] bool _acceptsContact(const Collider &other) const;
		void _watchActivation();
		void _clearContacts();

		using Geometry::BVH::Leaf::detachFromBVH;
		using Geometry::BVH::Leaf::refreshBoundingBox;
		using Geometry::BVH::Leaf::refreshCategoryMasks;

		mutable std::optional<Geometry::AxisAlignedBox> _boundingBox;
		OnEditionContractProvider _onEditionContractProvider;
		OnEditionContractProvider _onGroupEditionContractProvider;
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
		[[nodiscard]] CategoryMask getGroupMask() const noexcept override final;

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

		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionCallback callback);

		void setIsTrigger(bool value);
		[[nodiscard]] bool isTrigger() const noexcept
		{
			return _isTrigger;
		}
		[[nodiscard]] ContactProvider &OnEntry() noexcept
		{
			return _entry;
		}
		[[nodiscard]] ContactProvider &OnExit() noexcept
		{
			return _exit;
		}

		// Membership is independent of layer/tag membership and empty by default.
		void setGroupMask(GroupMask groups);
		void setGroups(const std::vector<std::string> &groups);
		void addGroup(const std::string &group);
		void removeGroup(const std::string &group);
		[[nodiscard]] bool hasGroup(const std::string &group) const;
		// Bilateral contact/physics filter. Unset dimensions accept all;
		// a present but empty mask accepts none. Explicit spatial queries
		// use their own filters instead.
		void setContactFilter(Filter filter);
		[[nodiscard]] const Filter &contactFilter() const noexcept
		{
			return _contactFilter;
		}
		// Counts refer to geometry pairs, not distinct entities.
		[[nodiscard]] std::size_t aabbContactCount() const noexcept;
		[[nodiscard]] std::size_t collisionContactCount() const noexcept;
		[[nodiscard]] std::size_t contactCount() const noexcept;
		// Legacy volume classifications are not emitted by mesh surfaces.
		[[nodiscard]] std::size_t penetrationCount() const noexcept;
		[[nodiscard]] std::size_t unclassifiedCollisionCount() const noexcept;
		[[nodiscard]] Collision::Channel &OnAABBIntersect() noexcept
		{
			return _aabbChannel;
		}
		[[nodiscard]] Collision::Channel &OnContact() noexcept
		{
			return _contactChannel;
		}
		// Retained for compatibility; mesh surface crossings use OnContact.
		[[nodiscard]] Collision::Channel &OnPenetration() noexcept
		{
			return _penetrationChannel;
		}
	};
}
