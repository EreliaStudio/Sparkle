#include "engine/ecs3d/entity3d.hpp"

#include "engine/ecs3d/transform3d.hpp"

namespace spk
{
	Entity3D::Entity3D(const std::string &name, Entity *parent) :
		Entity(name, parent),
		_transform(addComponent<Transform3D>("Transform"))
	{
		_onParentEditionContract = subscribeToParentEdition(
			[this](const Entity *) {
				_transform._notifyEdition();
			});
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
