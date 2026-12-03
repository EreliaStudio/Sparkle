#include "engine/engine_headless.hpp"

#include "core/context/update_context.hpp"
#include "engine/entity3d.hpp"
#include "exception.hpp"
#include "light/contributor.hpp"
#include "system/services.hpp"

#include <mutex>

namespace spk
{
	EngineHeadless::EngineHeadless() :
		_raycastService(new RaycastService(*this)),
		_shapeCastService(new ShapeCastService(*this)),
		_services(std::make_shared<const ServiceContainer>(ServiceContainer{_raycastService, _shapeCastService})),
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
	}

	EngineHeadless::~EngineHeadless()
	{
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
		_raycastService->_engine = nullptr;
		_shapeCastService->_engine = nullptr;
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

	std::optional<RaycastHit> EngineHeadless::raycast(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _raycastService->cast(ray, filter, excludedOwner);
	}

	bool EngineHeadless::raycastAny(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _raycastService->any(ray, filter, excludedOwner);
	}

	std::vector<RaycastHit> EngineHeadless::raycastAll(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _raycastService->all(ray, filter, excludedOwner);
	}

	ShapeCastReport EngineHeadless::shapeCastAll(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _shapeCastService->all(shape, transform, displacement, filter, excludedOwner);
	}

	ShapeCastReport EngineHeadless::shapeCastAll(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _shapeCastService->all(collider, displacement, filter, excludedOwner);
	}

	ShapeCastReport EngineHeadless::shapeCast(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _shapeCastService->cast(shape, transform, displacement, filter, excludedOwner);
	}

	ShapeCastReport EngineHeadless::shapeCast(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _shapeCastService->cast(collider, displacement, filter, excludedOwner);
	}

	ShapeCastAnyResult EngineHeadless::shapeCastAny(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _shapeCastService->any(shape, transform, displacement, filter, excludedOwner);
	}

	ShapeCastAnyResult EngineHeadless::shapeCastAny(const Collider &collider, const ShapeCasting::Point &displacement, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return _shapeCastService->any(collider, displacement, filter, excludedOwner);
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
