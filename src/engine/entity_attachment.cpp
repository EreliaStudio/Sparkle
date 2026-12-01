#include "engine/entity_attachment.hpp"

#include "engine/entity.hpp"

#include <stdexcept>

namespace spk
{
	EntityAttachment::EntityAttachment(
		const std::string &name,
		Entity *owner) :
		NameTrait(name)
	{
		activate();
		attach(owner);
	}

	EntityAttachment::EntityAttachment(Entity *owner) :
		EntityAttachment("Unnamed entity attachment", owner)
	{
	}

	void EntityAttachment::_validateContextChange(EngineHeadless *const &newContext) const
	{
		if (newContext != context())
		{
			throw std::logic_error("An attachment context follows its owner");
		}
	}

	void EntityAttachment::attach(Entity *owner)
	{
		if (_owner == owner)
		{
			return;
		}

		if (_collectionOwner != nullptr)
		{
			throw std::logic_error("A collection-owned attachment cannot be reattached");
		}

		OwnerContextualizableTrait::OnContextEditionContract nextContract;
		if (owner != nullptr)
		{
			nextContract = owner->subscribeToContextEdition(
				[this](EngineHeadless *const &, EngineHeadless *const &newContext) {
					OwnerContextualizableTrait::_changeContext(newContext);
				});
		}
		_owner = owner;
		_onOwnerContextEditionContract = std::move(nextContract);
		OwnerContextualizableTrait::_changeContext(_owner == nullptr ? nullptr : _owner->context());
	}

	void EntityAttachment::_detachFromDestroyedOwner()
	{
		_collectionOwner = nullptr;
		EntityAttachment::attach(nullptr);
	}

	Entity *EntityAttachment::owner()
	{
		return _owner;
	}

	const Entity *EntityAttachment::owner() const
	{
		return _owner;
	}

	bool EntityAttachment::isEffectivelyActive() const
	{
		return isActive() && (_owner == nullptr || _owner->isEffectivelyActive());
	}
}
