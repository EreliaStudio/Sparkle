#include "engine/engine_headless.hpp"

#include "core/context/update_context.hpp"
#include "engine/entity3d.hpp"
#include "engine/collision_system3d.hpp"
#include "exception.hpp"
#include "light/contributor.hpp"
#include "system/services.hpp"

#include <mutex>

namespace spk
{
	EngineHeadless::EngineHeadless() :
		_colliderQueryService(_collisionBVH),
		_intersectionService(_colliderQueryService),
		_raycastService(*this),
		_shapeCastService(*this),
		_services(Services::Data{}),
		_root("EngineHeadless root")
	{
		_lightAdditionContract = Registry<Light::Contributor, EngineHeadless *>::instance().subscribeToAddition(
			this,
			[this](EngineHeadless *const &, Light::Contributor *light) {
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

	EngineHeadless::~EngineHeadless()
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

		Registry<Entity, EngineHeadless *> &entityRegistry = Registry<Entity, EngineHeadless *>::instance();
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

	void EngineHeadless::addEntity(Entity *entity)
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

	void EngineHeadless::removeEntity(Entity *entity)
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

	void EngineHeadless::removeSystem(System &system)
	{
		system.attach(nullptr);
		unregisterSystem(system);
	}

	Entity &EngineHeadless::root() noexcept
	{
		return _root;
	}

	const Entity &EngineHeadless::root() const noexcept
	{
		return _root;
	}

	void EngineHeadless::handleGeometryChange(const spk::Rect2D &geometry)
	{
		_geometry = geometry;
		_root.setGeometry(_geometry);
	}

	const spk::Rect2D &EngineHeadless::geometry() const noexcept
	{
		return _geometry;
	}

	void EngineHeadless::updateState(UpdateContext &context)
	{
		const auto before = SystemCollection::snapshotElements();
		std::size_t activeCollisionSystems = 0;
		for (const auto &snapshot : before)
		{
			if (SystemCollection::containsSnapshotElement(snapshot) && snapshot.element->isActive() && dynamic_cast<CollisionSystem3D *>(snapshot.element) != nullptr)
			{
				++activeCollisionSystems;
			}
		}
		_collisionFrame.begin(activeCollisionSystems > 1);
		struct EndFrame
		{
			CollisionSystem3D::FrameCache &cache;
			~EndFrame()
			{
				cache.end();
			}
		} endFrame{_collisionFrame};
		for (const auto &snapshot : before)
		{
			if (SystemCollection::containsSnapshotElement(snapshot))
			{
				if (auto *collision = dynamic_cast<CollisionSystem3D *>(snapshot.element))
				{
					collision->_beginFrame();
				}
			}
		}
		_root.updateState(context);

		const auto systemSnapshot = SystemCollection::snapshotElements();
		for (const auto &snapshot : systemSnapshot)
		{
			if (SystemCollection::containsSnapshotElement(snapshot))
			{
				const auto *collision = dynamic_cast<const CollisionSystem3D *>(snapshot.element);
				if (collision == nullptr || !collision->_updatesAfterSystems())
				{
					snapshot.element->updateState(context);
				}
			}
		}
		for (const auto &snapshot : systemSnapshot)
		{
			if (SystemCollection::containsSnapshotElement(snapshot))
			{
				const auto *collision = dynamic_cast<const CollisionSystem3D *>(snapshot.element);
				if (collision != nullptr && collision->_updatesAfterSystems())
				{
					snapshot.element->updateState(context);
				}
			}
		}
	}
}
