#include "engine/entity.hpp"

#include <algorithm>
#include <functional>
#include <vector>

#include "core/context/update_context.hpp"

namespace spk
{
	namespace
	{
		void normalizeCategories(Entity::CategoryNames &names)
		{
			std::ranges::sort(names);
			names.erase(std::unique(names.begin(), names.end()), names.end());
		}
	}

	Entity::Entity(const std::string &name, Entity *parent) :
		NameTrait(name)
	{
		activate();
		_parentEditionContract = subscribeToParentEdition([this](const Entity *newParent) {
			_followParentContext(const_cast<Entity *>(newParent));
		});
		if (parent != nullptr)
		{
			setParent(*parent);
			setGeometry(parent->geometry());
		}
	}

	Entity::~Entity()
	{
		terminateLifeCycle();
	}

	void Entity::setLayers(CategoryNames layers)
	{
		normalizeCategories(layers);
		if (_layers == layers)
		{
			return;
		}
		const auto mask = NamedMaskRegistry::layers().registerNames(layers);
		_layers = std::move(layers);
		_layerMask = mask;
		_categoryEditionProvider.triggerAll(*this);
	}

	void Entity::setTags(CategoryNames tags)
	{
		normalizeCategories(tags);
		if (_tags == tags)
		{
			return;
		}
		const auto mask = NamedMaskRegistry::tags().registerNames(tags);
		_tags = std::move(tags);
		_tagMask = mask;
		_categoryEditionProvider.triggerAll(*this);
	}

	void Entity::addLayer(const std::string &layer)
	{
		if (hasLayer(layer))
		{
			return;
		}
		const auto mask = NamedMaskRegistry::layers().registerName(layer);
		_layers.insert(std::ranges::lower_bound(_layers, layer), layer);
		_layerMask |= mask;
		_categoryEditionProvider.triggerAll(*this);
	}

	void Entity::removeLayer(const std::string &layer)
	{
		if (!hasLayer(layer))
		{
			return;
		}
		const std::string name = layer;
		const auto mask = NamedMaskRegistry::layers().mask(name);
		std::erase(_layers, name);
		_layerMask &= ~mask;
		_categoryEditionProvider.triggerAll(*this);
	}

	bool Entity::hasLayer(const std::string &layer) const
	{
		return std::ranges::find(_layers, layer) != _layers.end();
	}

	void Entity::addTag(const std::string &tag)
	{
		if (hasTag(tag))
		{
			return;
		}
		const auto mask = NamedMaskRegistry::tags().registerName(tag);
		_tags.insert(std::ranges::lower_bound(_tags, tag), tag);
		_tagMask |= mask;
		_categoryEditionProvider.triggerAll(*this);
	}

	void Entity::removeTag(const std::string &tag)
	{
		if (!hasTag(tag))
		{
			return;
		}
		const std::string name = tag;
		const auto mask = NamedMaskRegistry::tags().mask(name);
		std::erase(_tags, name);
		_tagMask &= ~mask;
		_categoryEditionProvider.triggerAll(*this);
	}

	bool Entity::hasTag(const std::string &tag) const
	{
		return std::ranges::find(_tags, tag) != _tags.end();
	}

	Entity::OnCategoryEditionContract Entity::subscribeToCategoryEdition(OnCategoryEditionCallback callback)
	{
		return _categoryEditionProvider.subscribe(std::move(callback));
	}

	void Entity::_followParentContext(Entity *parent)
	{
		_parentContextEditionContract.resign();
		if (parent == nullptr)
		{
			changeContext(nullptr);
			return;
		}

		_parentContextEditionContract = parent->subscribeToContextEdition(
			[this](EngineHeadless *const &, EngineHeadless *const &newContext) {
				changeContext(newContext);
			});
		changeContext(parent->context());
	}

	bool Entity::_canUpdate() const
	{
		return isEffectivelyActive();
	}

	void Entity::_onGeometryChange(const spk::Rect2D &)
	{
	}

	void Entity::_afterGeometryChange(const spk::Rect2D &geometry)
	{
		const auto componentSnapshot = ComponentCollection::snapshotElements();
		for (const auto &snapshot : componentSnapshot)
		{
			if (ComponentCollection::containsSnapshotElement(snapshot))
			{
				snapshot.element->setGeometry(geometry);
			}
		}

		const auto behaviourSnapshot = BehaviourCollection::snapshotElements();
		for (const auto &snapshot : behaviourSnapshot)
		{
			if (BehaviourCollection::containsSnapshotElement(snapshot))
			{
				snapshot.element->setGeometry(geometry);
			}
		}

		const auto revision = _childMembershipRevision();
		const std::vector<Entity *> childSnapshot(children().begin(), children().end());
		for (Entity *child : childSnapshot)
		{
			if (child != nullptr && (revision == _childMembershipRevision() || std::ranges::binary_search(children(), child, std::less<Entity *>{})))
			{
				child->setGeometry(geometry);
			}
		}
	}

	bool Entity::isEffectivelyActive() const
	{
		return resolveInHierarchy([](const Entity &entity) {
			return entity.isActive();
		});
	}

	void Entity::_afterUpdate(UpdateContext &context)
	{
		const auto behaviourSnapshot = BehaviourCollection::snapshotElements();
		for (const auto &snapshot : behaviourSnapshot)
		{
			if (BehaviourCollection::containsSnapshotElement(snapshot))
			{
				snapshot.element->updateState(context);
			}
		}

		// Unchanged membership needs no per-child lookup. After a callback
		// mutates the hierarchy, use its default pointer ordering to validate
		// the remaining snapshot entries without scanning every sibling.
		const auto revision = _childMembershipRevision();
		const std::vector<Entity *> childSnapshot(children().begin(), children().end());
		for (Entity *child : childSnapshot)
		{
			if (child != nullptr && (revision == _childMembershipRevision() || std::ranges::binary_search(children(), child, std::less<Entity *>{})))
			{
				child->updateState(context);
			}
		}
	}
}
