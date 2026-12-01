#include "collision/collider.hpp"

#include "engine/engine_headless.hpp"

#include <stdexcept>
#include <utility>

namespace spk
{
	Collider::Collider(const std::string &name) :
		Component3D(name)
	{
		_contextEditionContract = subscribeToContextEdition([this](EngineHeadless *const &oldContext, EngineHeadless *const &newContext) {
			_onContextEdition(oldContext, newContext);
		});
	}

	Collider::~Collider() = default;

	void Collider::_onContextEdition(EngineHeadless *oldContext, EngineHeadless *newContext)
	{
		// Context events run before context() is assigned. Never dereference
		// the old context: intrusive membership is the source of truth.
		if (oldContext != nullptr || newContext != nullptr)
		{
			detachFromBVH();
		}
		if (newContext != nullptr && Component::owner() != nullptr)
		{
			newContext->_collisionBVH.insert(*this);
		}
	}

	void Collider::_onOwnerDestruction()
	{
		// The owner may already be in its Entity base destructor. Do not
		// downcast it, sample geometry, or publish a geometry edition.
		detachFromBVH();
		_transformEditionContract.resign();
		_categoryEditionContract.resign();
		_ownerDestructionContract.resign();
		Component3D::attach(nullptr);
		_boundingBox.reset();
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
					_onEditionContractProvider.trigger(*this);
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
		_boundingBox.reset();
		Component3D::attach(owner3D);
		_transformEditionContract = std::move(nextContract);
		_categoryEditionContract = std::move(nextCategoryContract);
		_ownerDestructionContract = std::move(nextDestructionContract);
		refreshCategoryMasks();

		// Registration already sampled the new owner geometry. Same-context
		// reattachment instead keeps the existing leaf and refreshes it.
		if (context() != nullptr && previousContext != context())
		{
			_onEditionContractProvider.trigger(*this);
		}
		else
		{
			_notifyEdition();
		}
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
		_boundingBox.reset();
		refreshBoundingBox();
		_onEditionContractProvider.trigger(*this);
	}

	Collider::OnEditionContract Collider::subscribeToEdition(OnEditionCallback callback)
	{
		return _onEditionContractProvider.subscribe(std::move(callback));
	}
}
