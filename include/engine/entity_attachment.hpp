#pragma once

#include "design_pattern/trait/activable_trait.hpp"
#include "design_pattern/trait/name_trait.hpp"
#include "engine/contextualizable_trait.hpp"

#include <string>

namespace spk
{
	class EngineHeadless;
	class Entity;

	class EntityAttachment : public ContextualizableTrait<EngineHeadless *>,
							 public ActivableTrait,
							 public NameTrait
	{
	private:
		using OwnerContextualizableTrait = ContextualizableTrait<EngineHeadless *>;

		friend class Entity;

		Entity *_owner = nullptr;
		Entity *_collectionOwner = nullptr;

		// Context changes originate exclusively from attachment/owner transitions.
		using OwnerContextualizableTrait::changeContext;
		void _validateContextChange(EngineHeadless *const &newContext) const override final;
		OwnerContextualizableTrait::OnContextEditionContract _onOwnerContextEditionContract;

	protected:
		void _detachFromDestroyedOwner();

		[[nodiscard]] bool _isCollectionOwned() const noexcept
		{
			return _collectionOwner != nullptr;
		}

	public:
		EntityAttachment(
			const std::string &name = "Unnamed entity attachment",
			Entity *owner = nullptr);
		explicit EntityAttachment(Entity *owner);

		virtual ~EntityAttachment() = default;

		virtual void attach(Entity *owner);

		[[nodiscard]] virtual Entity *owner();
		[[nodiscard]] virtual const Entity *owner() const;
		[[nodiscard]] bool isEffectivelyActive() const;
	};
}
