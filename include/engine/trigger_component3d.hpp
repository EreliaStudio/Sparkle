#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>

#include "collision/collider.hpp"
#include "design_pattern/contract_provider.hpp"
#include "engine/component3d.hpp"

namespace spk
{
	class TriggerSystem3D;

	// Entity identity survives collider replacement. The borrowed entity is
	// null if it was destroyed before a queued notification is delivered.
	class TriggerHit
	{
	private:
		friend class TriggerSystem3D;
		std::uint64_t _entityId;
		const Entity3D *_entity;
		std::weak_ptr<int> _lifetime;

		TriggerHit(std::uint64_t entityId, const Entity3D *entity, std::weak_ptr<int> lifetime) :
			_entityId(entityId),
			_entity(entity),
			_lifetime(std::move(lifetime))
		{
		}

	public:
		[[nodiscard]] std::uint64_t entityId() const noexcept
		{
			return _entityId;
		}

		[[nodiscard]] const Entity3D *entity() const noexcept
		{
			return _lifetime.expired() ? nullptr : _entity;
		}
	};

	class TriggerComponent3D final : public Component3D
	{
	public:
		inline static const Collider::GroupMask TriggerMask = NamedMaskRegistry::groups().registerName("Trigger");

		class Channel
		{
		private:
			friend class TriggerSystem3D;
			ContractProvider<TriggerHit> _provider;

		public:
			using Contract = ContractProvider<TriggerHit>::Contract;
			using Callback = ContractProvider<TriggerHit>::callback_type;

			[[nodiscard]] Contract subscribe(Callback callback)
			{
				return _provider.subscribe(std::move(callback));
			}
		};

	private:
		friend class TriggerSystem3D;
		inline static std::atomic_uint64_t _nextId{1};
		const std::uint64_t _id = _nextId.fetch_add(1, std::memory_order_relaxed);
		std::shared_ptr<int> _lifetime = std::make_shared<int>(0);
		Collider::Filter _filter;
		Channel _entry, _stay, _exit;

	public:
		explicit TriggerComponent3D(const std::string &name = "Trigger component") :
			Component3D(name)
		{
		}

		// Selects target colliders; the owner supplies the zone meshes through
		// the Trigger group. Each zone mesh must be closed and consistently wound.
		void setFilter(Collider::Filter filter)
		{
			_filter = std::move(filter);
		}

		[[nodiscard]] const Collider::Filter &filter() const noexcept
		{
			return _filter;
		}

		[[nodiscard]] Channel &OnEntry() noexcept
		{
			return _entry;
		}

		[[nodiscard]] Channel &OnStay() noexcept
		{
			return _stay;
		}

		[[nodiscard]] Channel &OnExit() noexcept
		{
			return _exit;
		}
	};
}
