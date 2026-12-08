#include "collision/collider.hpp"

#include "engine/engine_headless.hpp"
#include "exception.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

namespace spk
{
	Collider::Collider(const std::string &name) :
		Component3D(name)
	{
		_activationContract = subscribeToActivation([this]() {
			_refreshContacts();
		});
		_deactivationContract = subscribeToDeactivation([this]() {
			_refreshContacts();
		});
		_contextEditionContract = subscribeToContextEdition([this](EngineHeadless *const &oldContext, EngineHeadless *const &newContext) {
			_onContextEdition(oldContext, newContext);
		});
	}

	Collider::~Collider()
	{
		detachFromBVH();
		_contactLifetime.reset();
		try
		{
			_clearContacts();
		} catch (...)
		{
			logException(std::current_exception(), "Collider contact exit failed during destruction");
		}
	}

	void Collider::_onContextEdition(EngineHeadless *oldContext, EngineHeadless *newContext)
	{
		++_shapeRevision;
		// The context is committed. Never dereference the old engine:
		// intrusive membership is the source of truth.
		if (oldContext != nullptr || newContext != nullptr)
		{
			detachFromBVH();
		}
		if (newContext != nullptr && Component::owner() != nullptr && hasGeometry())
		{
			newContext->_collisionBVH.insert(*this);
		}
		_watchActivation();
		_refreshContacts();
	}

	void Collider::_onOwnerDestruction()
	{
		// The owner may already be in its Entity base destructor. Do not
		// downcast it, sample geometry, or publish a geometry edition.
		detachFromBVH();
		_transformEditionContract.resign();
		_categoryEditionContract.resign();
		_ownerDestructionContract.resign();
		++_shapeRevision;
		_boundingBox.reset();
		_ancestorActivation.clear();
		_ancestorDeactivation.clear();
		_ancestorParent.clear();
		try
		{
			_clearContacts();
		} catch (...)
		{
			logException(std::current_exception(), "Collider contact exit failed during owner destruction");
		}
		try
		{
			_detachFromDestroyedOwner();
		} catch (...)
		{
			refreshCategoryMasks();
			throw;
		}
		refreshCategoryMasks();
	}

	CategoryMask Collider::getLayerMask() const noexcept
	{
		return owner() == nullptr ? CategoryMask{} : owner()->layerMask();
	}

	CategoryMask Collider::getTagMask() const noexcept
	{
		return owner() == nullptr ? CategoryMask{} : owner()->tagMask();
	}

	CategoryMask Collider::getGroupMask() const noexcept
	{
		return _groups;
	}

	void Collider::setIsTrigger(bool value)
	{
		if (_isTrigger == value)
		{
			return;
		}
		_isTrigger = value;
		const std::weak_ptr<int> lifetime = _contactLifetime;
		_refreshContacts();
		if (!lifetime.expired())
		{
			_onGroupEditionContractProvider.triggerAll(*this);
		}
		if (!lifetime.expired())
		{
			_onEditionContractProvider.triggerAll(*this);
		}
	}

	void Collider::setGroupMask(GroupMask groups)
	{
		if (_groups == groups)
		{
			return;
		}
		_groups = groups;
		refreshCategoryMasks();
		const std::weak_ptr<int> lifetime = _contactLifetime;
		_refreshContacts();
		if (!lifetime.expired())
		{
			_onGroupEditionContractProvider.triggerAll(*this);
		}
		if (!lifetime.expired())
		{
			_onEditionContractProvider.triggerAll(*this);
		}
	}

	void Collider::setGroups(const std::vector<std::string> &groups)
	{
		setGroupMask(NamedMaskRegistry::groups().registerNames(groups));
	}

	void Collider::addGroup(const std::string &group)
	{
		setGroupMask(groupMask() | NamedMaskRegistry::groups().registerName(group));
	}

	void Collider::removeGroup(const std::string &group)
	{
		setGroupMask(groupMask() & ~NamedMaskRegistry::groups().mask(group));
	}

	bool Collider::hasGroup(const std::string &group) const
	{
		return (groupMask() & NamedMaskRegistry::groups().mask(group)).any();
	}

	void Collider::attach(Entity *owner)
	{
		if (owner == Component::owner())
		{
			return;
		}

		if (_isCollectionOwned())
		{
			throw std::logic_error("A collection-owned collider cannot be reattached");
		}

		// Validate before changing the current subscription or owner.
		Entity3D *owner3D = dynamic_cast<Entity3D *>(owner);
		if (owner != nullptr && owner3D == nullptr)
		{
			throw std::invalid_argument("A Collider can only be attached to an Entity3D");
		}

		Transform3D::OnEditionContract nextContract;
		Entity::OnCategoryEditionContract nextCategoryContract;
		LifeCycle::DestructionContract nextDestructionContract;
		if (owner3D != nullptr)
		{
			nextDestructionContract = owner3D->subscribeToDestruction([this]() {
				_onOwnerDestruction();
			});
			nextCategoryContract = owner3D->subscribeToCategoryEdition([this](const Entity &entity) {
				if (&entity == this->owner())
				{
					refreshCategoryMasks();
					const std::weak_ptr<int> lifetime = _contactLifetime;
					_refreshContacts();
					if (!lifetime.expired())
					{
						_onEditionContractProvider.triggerAll(*this);
					}
				}
			});
			nextContract = owner3D->transform().subscribeToEdition([this](const Transform3D &transform) {
				if (transform.owner() == this->owner())
				{
					_notifyEdition();
				}
			});
		}

		EngineHeadless *previousContext = context();
		const std::weak_ptr<int> lifetime = _contactLifetime;
		++_shapeRevision;
		_boundingBox.reset();
		std::exception_ptr failure;
		try
		{
			Component3D::attach(owner3D);
		} catch (...)
		{
			if (Component::owner() != owner3D)
			{
				throw;
			}
			failure = std::current_exception();
		}
		if (lifetime.expired())
		{
			return;
		}
		_transformEditionContract = std::move(nextContract);
		_categoryEditionContract = std::move(nextCategoryContract);
		_ownerDestructionContract = std::move(nextDestructionContract);
		refreshCategoryMasks();
		_watchActivation();

		if (failure)
		{
			std::rethrow_exception(failure);
		}

		// Registration already sampled the new owner geometry. Same-context
		// reattachment instead keeps the existing leaf and refreshes it.
		if (context() != nullptr && previousContext != context())
		{
			_onEditionContractProvider.triggerAll(*this);
		}
		else
		{
			_notifyEdition();
		}
	}

	bool Collider::hasGeometry() const noexcept
	{
		return true;
	}

	const Geometry::AxisAlignedBox &Collider::boundingBox() const
	{
		if (!_boundingBox.has_value())
		{
			const auto bounds = _computeBoundingBox();
			if (!bounds.isValid())
			{
				throw std::invalid_argument("A collider requires finite, ordered world bounds");
			}
			_boundingBox = bounds;
		}
		return *_boundingBox;
	}

	void Collider::_notifyEdition()
	{
		++_shapeRevision;
		_boundingBox.reset();
		try
		{
			// Invalid geometry is not a valid broad-phase candidate. A later
			// valid edition restores automatic engine membership.
			if (!hasGeometry())
			{
				detachFromBVH();
			}
			else if (context() != nullptr && !context()->_collisionBVH.contains(*this))
			{
				detachFromBVH();
				context()->_collisionBVH.insert(*this);
			}
			else
			{
				refreshBoundingBox();
			}
		} catch (...)
		{
			detachFromBVH();
			_clearContacts();
			throw;
		}
		const std::weak_ptr<int> lifetime = _contactLifetime;
		_refreshContacts();
		if (!lifetime.expired())
		{
			_onEditionContractProvider.triggerAll(*this);
		}
	}

	Collider::OnEditionContract Collider::subscribeToEdition(OnEditionCallback callback)
	{
		return _onEditionContractProvider.subscribe(std::move(callback));
	}
}
