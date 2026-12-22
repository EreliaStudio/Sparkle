#pragma once

#include <concepts>
#include <functional>
#include <iterator>
#include <regex>
#include <unordered_map>
#include <utility>

#include "engine/ecs/entity.hpp"
#include "engine/ecs/query/query.hpp"

namespace spk
{
	template <typename TAttachment, typename TFamily>
		requires(std::derived_from<TAttachment, TFamily> && (std::same_as<TFamily, Component> || std::same_as<TFamily, Behaviour>))
	class ContainAttachment : public Query<Entity, Simulation *>::Operation
	{
	private:
		using Context = Simulation *;
		using ElementSet = typename Query<Entity, Context>::ElementSet;
		static constexpr bool IsComponent = std::same_as<TFamily, Component>;
		using Attachment = TFamily;
		using Contract = typename ContractProvider<Attachment &>::Contract;

		struct Subscription
		{
			Contract addition;
			Contract removal;
			Contract nameEdition;

			[[nodiscard]] bool isValid() const noexcept
			{
				return addition.isValid() && removal.isValid() && nameEdition.isValid();
			}
		};

		using EntitySubscriptions = std::unordered_map<Entity *, Subscription>;
		std::unordered_map<Context, EntitySubscriptions> _subscriptions;
		std::function<bool(Entity *)> _predicate;

		template <typename... TArguments>
		[[nodiscard]] static bool _contains(Entity *entity, const TArguments &...arguments)
		{
			if constexpr (IsComponent)
			{
				return entity->getComponent<TAttachment>(arguments...) != nullptr;
			}
			else
			{
				return entity->getBehaviour<TAttachment>(arguments...) != nullptr;
			}
		}

		void _subscribe(Context context, Entity *entity)
		{
			auto &subscriptions = _subscriptions[context];
			if (const auto it = subscriptions.find(entity); it != subscriptions.end() && it->second.isValid())
			{
				return;
			}
			const auto invalidate = [this, context](Attachment &attachment) {
				if (dynamic_cast<TAttachment *>(&attachment) != nullptr)
				{
					this->invalidate(context);
				}
			};
			Subscription subscription;
			if constexpr (IsComponent)
			{
				subscription.addition = entity->subscribeToComponentAddition(invalidate);
				subscription.removal = entity->subscribeToComponentRemoval(invalidate);
				subscription.nameEdition = entity->subscribeToComponentNameEdition(invalidate);
			}
			else
			{
				subscription.addition = entity->subscribeToBehaviourAddition(invalidate);
				subscription.removal = entity->subscribeToBehaviourRemoval(invalidate);
				subscription.nameEdition = entity->subscribeToBehaviourNameEdition(invalidate);
			}
			subscriptions.insert_or_assign(entity, std::move(subscription));
		}

		void _updateSubscriptions(Context context, const ElementSet &elements)
		{
			auto &subscriptions = _subscriptions[context];
			for (auto it = subscriptions.begin(); it != subscriptions.end();)
			{
				it = elements.contains(it->first) ? std::next(it) : subscriptions.erase(it);
			}
			for (Entity *entity : elements)
			{
				_subscribe(context, entity);
			}
		}

	public:
		ContainAttachment() :
			_predicate([](Entity *entity) {
				return _contains(entity);
			})
		{
		}

		explicit ContainAttachment(const std::regex &expression) :
			_predicate([expression](Entity *entity) {
				return _contains(entity, expression);
			})
		{
		}

		template <typename TPredicate>
			requires std::predicate<const TPredicate &, TAttachment *>
		explicit ContainAttachment(const TPredicate &predicate) :
			_predicate([predicate](Entity *entity) {
				return _contains(entity, predicate);
			})
		{
		}

		void execute(ElementSet &currentElements, const Context &context) override
		{
			_updateSubscriptions(context, currentElements);
			for (auto it = currentElements.begin(); it != currentElements.end();)
			{
				it = _predicate(*it) ? std::next(it) : currentElements.erase(it);
			}
		}
	};
}
