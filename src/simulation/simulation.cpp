#include "simulation/simulation.hpp"

#include "base/exception.hpp"
#include "runtime/update_context.hpp"
#include "simulation/entity3d.hpp"
#include "simulation/light/contributor.hpp"
#include "simulation/services.hpp"

#include <mutex>

namespace spk
{
	Simulation::Simulation() :
		_colliderQueryService(_collisionBVH),
		_intersectionService(_colliderQueryService),
		_raycastService(_collisionBVH),
		_shapeCastService(*this),
		_services(Services::Data{}),
		_root("Simulation root")
	{
		_lightAdditionContract = Registry<Light::Contributor, Simulation *>::instance().subscribeToAddition(
			this,
			[this](Simulation *const &, Light::Contributor *light) {
				const std::scoped_lock lock(_lightRegistrationMutex);
				const std::uint64_t nextOrder = Light::Contributor::nextRegistrationOrder(_lastLightRegistrationOrder);
				light->_setRegistrationOrder(nextOrder);
				_lastLightRegistrationOrder = nextOrder;
			});
		_root.changeContext(this);
		_services._data->colliders = &_colliderQueryService;
		_services._data->intersection = &_intersectionService;
		_services._data->raycast = &_raycastService;
		_services._data->shapeCast = &_shapeCastService;
	}

	Simulation::~Simulation()
	{
		_services._data->colliders = nullptr;
		_services._data->intersection = nullptr;
		_services._data->raycast = nullptr;
		_services._data->shapeCast = nullptr;
		while (!_root.children().empty())
		{
			try
			{
				_root.children().back()->clearParent();
			} catch (...)
			{
				logException(std::current_exception(), "Entity detachment observer failed during engine destruction");
			}
		}

		Registry<Entity, Simulation *> &entityRegistry = Registry<Entity, Simulation *>::instance();
		while (!entityRegistry.elements(this).empty())
		{
			try
			{
				(*entityRegistry.elements(this).begin())->changeContext(nullptr);
			} catch (...)
			{
				logException(std::current_exception(), "Context observer failed during engine destruction");
			}
		}

		while (!systems().empty())
		{
			removeSystem(*systems().back());
		}
	}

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
