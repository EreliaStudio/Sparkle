#include "engine/entity3d.hpp"

#include "engine/transform3d.hpp"

namespace spk
{
	Entity3D::Entity3D(const std::string &name, Entity *parent) :
		Entity(name, parent),
		_transform(addComponent<Transform3D>("Transform"))
	{
		_onParentEditionContract = subscribeToParentEdition(
			[this](const Entity *) {
				_followParentTransform();
				_transform._notifyEdition();
			});
		_followParentTransform();
	}

	void Entity3D::_followParentTransform()
	{
		_onParentTransformEditionContract.resign();
		auto *parentEntity = parent();
		if (parentEntity == nullptr)
		{
			return;
		}
		if (auto *parentTransform = parentEntity->getComponent<Transform3D>(); parentTransform != nullptr)
		{
			_onParentTransformEditionContract = parentTransform->subscribeToEdition([this](const Transform3D &) {
				// The ancestor invalidates the descendant world caches before
				// dispatching its edition. Propagate the notification only.
				_transform._onEditionContractProvider.trigger(_transform);
			});
		}
	}

	Transform3D &Entity3D::transform()
	{
		return _transform;
	}

	const Transform3D &Entity3D::transform() const
	{
		return _transform;
	}
}
