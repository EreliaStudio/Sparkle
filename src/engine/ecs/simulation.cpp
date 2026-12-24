#include "engine/ecs/simulation.hpp"

#include "core/base/exception.hpp"
#include "core/runtime/update_context.hpp"

namespace spk
{
	void Simulation::addEntity(Entity *entity)
	{
		if (entity == nullptr)
		{
			return;
		}

		if (entity == &_root)
		{
			return;
		}
		entity->setParent(_root);
		entity->changeContext(this);
		entity->setGeometry(_geometry);
	}

	void Simulation::removeEntity(Entity *entity)
	{
		if (entity == nullptr)
		{
			return;
		}

		if (entity->context() != this || entity == &_root)
		{
			return;
		}
		entity->clearParent();
		entity->changeContext(nullptr);
	}

	void Simulation::removeSystem(System &system)
	{
		system.attach(nullptr);
		unregisterSystem(system);
	}

	Entity &Simulation::root() noexcept
	{
		return _root;
	}

	const Entity &Simulation::root() const noexcept
	{
		return _root;
	}

	void Simulation::handleGeometryChange(const spk::Rect2D &geometry)
	{
		_geometry = geometry;
		_root.setGeometry(_geometry);
	}

	const spk::Rect2D &Simulation::geometry() const noexcept
	{
		return _geometry;
	}

	void Simulation::updateState(UpdateContext &context)
	{
		_root.updateState(context);

		const auto systemSnapshot = SystemCollection::snapshotElements();
		for (const auto &snapshot : systemSnapshot)
		{
			if (SystemCollection::containsSnapshotElement(snapshot))
			{
				snapshot.element->updateState(context);
			}
		}
	}
}
