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
		if (owner3D != nullptr)
		{
			nextContract = owner3D->transform().subscribeToEdition([this](const Transform3D &transform) {
				if (transform.owner() == this->owner())
				{
					_notifyEdition();
				}
			});
		}

		Component3D::attach(owner3D);
		_transformEditionContract = std::move(nextContract);
		_notifyEdition();
	}

	void Collider::_notifyEdition()
	{
		_onEditionContractProvider.trigger(*this);
	}

	Collider::OnEditionContract Collider::subscribeToEdition(OnEditionCallback callback)
	{
		return _onEditionContractProvider.subscribe(std::move(callback));
	}
}
