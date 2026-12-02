#include "engine/engine_headless.hpp"

#include "../collision/mesh_contact.hpp"
#include "core/context/update_context.hpp"
#include "engine/entity3d.hpp"
#include "exception.hpp"
#include "light/contributor.hpp"

#include <algorithm>
#include <mutex>
#include <tuple>

namespace spk
{
	EngineHeadless::EngineHeadless() :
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

	bool EngineHeadless::_visitRayHits(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner, const std::function<bool(const RaycastHit &)> &visitor) const
	{
		return _collisionBVH.queryRay(ray, filter, [&](const Geometry::BVH::Leaf &leaf) {
			const auto &collider = static_cast<const Collider &>(leaf);
			if (!collider.isEffectivelyActive() || (excludedOwner != nullptr && collider.owner() == excludedOwner))
			{
				return true;
			}
			std::vector<Collider::ContactShape> shapes;
			collider._collectContactShapes(shapes);
			for (const auto &shape : shapes)
			{
				if (shape.shape && ray.intersect(shape.bounds, ray.length()))
				{
					const auto hit = MeshContact::raycast(*shape.shape, shape.transform, ray);
					if (hit && !visitor({shape.participant, ray.pointAt(hit->distance), hit->normal, hit->distance}))
					{
						return false;
					}
				}
			}
			return true;
		});
	}

	namespace
	{
		bool nearer(const RaycastHit &a, const RaycastHit &b)
		{
			return std::tie(a.distance, a.participant.colliderId, a.participant.elementId, a.participant.geometryIndex) <
				std::tie(b.distance, b.participant.colliderId, b.participant.elementId, b.participant.geometryIndex);
		}
	}

	std::optional<RaycastHit> EngineHeadless::raycast(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		std::optional<RaycastHit> result;
		_visitRayHits(ray, filter, excludedOwner, [&](const RaycastHit &hit) {
			if (!result || nearer(hit, *result))
			{
				result = hit;
			}
			return true;
		});
		return result;
	}

	bool EngineHeadless::raycastAny(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		return !_visitRayHits(ray, filter, excludedOwner, [](const RaycastHit &) {
			return false;
		});
	}

	std::vector<RaycastHit> EngineHeadless::raycastAll(const Geometry::Ray &ray, const Geometry::BVH::Filter &filter, const Entity *excludedOwner) const
	{
		std::vector<RaycastHit> result;
		_visitRayHits(ray, filter, excludedOwner, [&](const RaycastHit &hit) {
			result.push_back(hit);
			return true;
		});
		std::sort(result.begin(), result.end(), nearer);
		return result;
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
