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

	void EntityAttachment::changeContext(EngineHeadless *const &newContext)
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

		_onOwnerContextEditionContract.resign();
		_owner = owner;

		if (_owner == nullptr)
		{
			OwnerContextualizableTrait::changeContext(nullptr);
			return;
		}

		OwnerContextualizableTrait::changeContext(_owner->context());
		_onOwnerContextEditionContract = _owner->subscribeToContextEdition(
			[this](EngineHeadless *const &, EngineHeadless *const &newContext) {
				OwnerContextualizableTrait::changeContext(newContext);
			});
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
