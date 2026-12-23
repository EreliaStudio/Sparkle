#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/base/contract_provider.hpp"
#include "core/geometry/bvh.hpp"
#include "core/geometry/geometric_mesh.hpp"
#include "engine/collision/hit.hpp"
#include "engine/ecs3d/component3d.hpp"
#include "engine/ecs/entity.hpp"
#include "engine/ecs3d/transform3d.hpp"

namespace spk
{
	class Collider;
	class Simulation;
	class PhysicsComponent3D;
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

		// Filters the representative collider-pair hit; no separate provider or state.
		class ElementContacts
		{
		private:
			Collider &_collider;
			std::uint64_t _elementId;

		public:
			class Selection
			{
			private:
				ContactProvider &_provider;
				std::uint64_t _elementId;

			public:
				Selection(ContactProvider &provider, std::uint64_t elementId) :
					_provider(provider),
					_elementId(elementId)
				{
				}

				[[nodiscard]] ContactContract subscribe(ContactCallback callback)
				{
					return _provider.subscribe([id = _elementId, callback = std::move(callback)](const CollisionHit &hit) {
						if (hit.self.elementId == id)
						{
							callback(hit);
						}
					});
				}
			};

			ElementContacts(Collider &collider, std::uint64_t elementId) :
				_collider(collider),
				_elementId(elementId)
			{
			}

			[[nodiscard]] Selection OnEntry()
			{
				return {_collider.OnEntry(), _elementId};
			}
			[[nodiscard]] Selection OnExit()
			{
				return {_collider.OnExit(), _elementId};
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
		friend class Simulation;
		friend class RaycastService;
		friend class IntersectionService;
		friend class ShapeCastService;
		friend class ShapeCastRenderer;
		friend class PhysicsSystem3D;
		friend class PhysicsComponent3D;
		friend class ColliderRenderer;

		enum class ContactEvent
		{
			Entry,
			Exit
		};
		struct Contact
		{
			CollisionHit hit;
			std::weak_ptr<int> otherLifetime;
			std::optional<std::pair<std::size_t, std::size_t>> meshHint{};
			bool surfaceSeparationChecked = false;
		};
		using ContactKey = std::tuple<std::uint64_t, std::uint64_t, std::size_t, std::uint64_t, std::size_t>;
		using Contacts = std::map<ContactKey, Contact>;

		inline static std::atomic_uint64_t _nextContactId{1};
		const std::uint64_t _contactId = _nextContactId.fetch_add(1, std::memory_order_relaxed);
		std::shared_ptr<int> _contactLifetime = std::make_shared<int>(0);
		Contacts _contacts;
		std::unordered_set<PhysicsComponent3D *> _supportedObjects;
		Geometry::BVH::Filter _contactFilter;
		GroupMask _groups;
		ContactProvider _entry, _exit;
		bool _isTrigger = false;
		ActivableTrait::ActivationContract _activationContract;
		ActivableTrait::DeactivationContract _deactivationContract;
		std::vector<ActivableTrait::ActivationContract> _ancestorActivation;
		std::vector<ActivableTrait::DeactivationContract> _ancestorDeactivation;
		std::vector<Entity::OnParentEditionContract> _ancestorParent;

		static ContactKey _contactKey(const CollisionHit &hit);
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

		void _onContextEdition(Simulation *oldContext, Simulation *newContext);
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
		// Number of mesh pairs in contact (blocking surfaces within ContactTolerance,
		// or exact trigger surface/volume overlap). Entry and Exit are
		// published once per collider pair, not once per mesh pair.
		[[nodiscard]] std::size_t contactCount() const noexcept;
		// Borrowed reverse support relation. Do not retain elements beyond
		// their ECS lifetime or iterate across callbacks that edit grounding.
		[[nodiscard]] const std::unordered_set<PhysicsComponent3D *> &supportedObjects() const noexcept;
		[[nodiscard]] std::size_t penetrationCount() const noexcept;
	};
}
