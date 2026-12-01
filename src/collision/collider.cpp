#include "collision/collider.hpp"

#include <stdexcept>
#include <utility>

namespace spk
{
	Collider::Collider(const std::string &name) :
		Component3D(name)
	{
	}

	Collider::~Collider() = default;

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
		if (owner == this->owner())
		{
			return;
		}

		// Validate before changing the current subscription or owner.
		Entity3D *owner3D = dynamic_cast<Entity3D *>(owner);
		if (owner != nullptr && owner3D == nullptr)
		{
			throw std::invalid_argument("A Collider can only be attached to an Entity3D");
		}

		Transform3D::OnEditionContract nextContract;
		Entity::OnCategoryEditionContract nextCategoryContract;
		if (owner3D != nullptr)
		{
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

		Component3D::attach(owner3D);
		_transformEditionContract = std::move(nextContract);
		_categoryEditionContract = std::move(nextCategoryContract);
		refreshCategoryMasks();
		_notifyEdition();
	}

	void Collider::_notifyEdition()
	{
		refreshBoundingBox();
		_onEditionContractProvider.trigger(*this);
	}

	Collider::OnEditionContract Collider::subscribeToEdition(OnEditionCallback callback)
	{
		return _onEditionContractProvider.subscribe(std::move(callback));
	}
}
