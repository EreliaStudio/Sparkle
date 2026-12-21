#include "simulation/model3d/object_base.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
	void validateRotation(const spk::Quaternion &rotation)
	{
		const float lengthSquared = rotation.dot(rotation);
		if (!std::isfinite(lengthSquared) || lengthSquared <= 0.0f)
		{
			throw spk::Exception("AttachmentNode rotation must be a finite non-zero quaternion");
		}
	}

	void validateScale(const spk::Vector3 &scale)
	{
		if (!std::isfinite(scale.x) || !std::isfinite(scale.y) || !std::isfinite(scale.z) ||
			scale.x <= 0.0f || scale.y <= 0.0f || scale.z <= 0.0f)
		{
			throw spk::Exception("Model3D scale must be finite and strictly positive");
		}
	}

	spk::Quaternion eulerRotation(const spk::Vector3 &euler)
	{
		if (!std::isfinite(euler.x) || !std::isfinite(euler.y) || !std::isfinite(euler.z))
		{
			throw spk::Exception("AttachmentNode Euler angles must be finite");
		}
		return spk::Quaternion::fromEuler(euler);
	}
}

namespace spk::Model3D
{
	AttachmentNode::AttachmentNode(
		ObjectBase::ElementNode &owner, const Blueprint::Element::AttachmentPoint &definition) :
		_owner(&owner),
		_definition(&definition),
		_transform(definition.transform())
	{
	}

	AttachmentNode::~AttachmentNode() = default;

	const Blueprint::Element::AttachmentPoint &AttachmentNode::definition() const noexcept
	{
		return *_definition;
	}

	ObjectBase::ElementNode &AttachmentNode::owner() noexcept
	{
		return *_owner;
	}

	const ObjectBase::ElementNode &AttachmentNode::owner() const noexcept
	{
		return *_owner;
	}

	const Quaternion &AttachmentNode::rotation() const noexcept
	{
		return _rotation;
	}

	const Vector3 &AttachmentNode::scale() const noexcept
	{
		return _scale;
	}

	const Matrix4x4 &AttachmentNode::rotationMatrix() const noexcept
	{
		return _rotationMatrix;
	}

	const Matrix4x4 &AttachmentNode::transform() const noexcept
	{
		return _transform;
	}

	void AttachmentNode::_refreshTransform()
	{
		_transform = _definition->transform() * _rotationMatrix * Matrix4x4::scale(_scale);
		for (const Attachable *child : _owner->children())
		{
			if (child->parentAttachment() == this)
			{
				child->_invalidateTransform();
			}
		}
		_owner->instance()._notifyEdition();
	}

	void AttachmentNode::setRotation(const Quaternion &rotation)
	{
		validateRotation(rotation);
		const auto normalized = rotation.normalized();
		const auto matrix = Matrix4x4::rotation(normalized);
		if (_rotationMatrix == matrix)
		{
			return;
		}
		_rotation = normalized;
		_rotationMatrix = matrix;
		_refreshTransform();
	}

	void AttachmentNode::setRotation(const Vector3 &euler)
	{
		setRotation(eulerRotation(euler));
	}

	void AttachmentNode::rotate(const Quaternion &rotation)
	{
		validateRotation(rotation);
		setRotation(_rotation * rotation.normalized());
	}

	void AttachmentNode::rotate(const Vector3 &euler)
	{
		rotate(eulerRotation(euler));
	}

	void AttachmentNode::setScale(const Vector3 &scale)
	{
		validateScale(scale);
		if (_scale == scale)
		{
			return;
		}
		_scale = scale;
		_refreshTransform();
	}

	std::size_t AttachmentNode::attachedCount() const noexcept
	{
		return _bound.size();
	}

	ObjectBase &AttachmentNode::_attachOwned(std::unique_ptr<ObjectBase> instance)
	{
		if (!instance || instance->parentAttachment() != nullptr)
		{
			throw spk::Exception("AttachmentNode cannot attach an invalid or already attached instance");
		}
		_bound.push_back(std::move(instance));
		try
		{
			_owner->_addChild(*_bound.back());
		} catch (...)
		{
			_bound.pop_back();
			throw;
		}
		ObjectBase &result = *_bound.back();
		result._parentAttachment = this;
		result._invalidateTransform();
		_owner->instance()._notifyEdition();
		return result;
	}

	ObjectBase &AttachmentNode::attach(const Blueprint &assembly)
	{
		return _attachOwned(std::make_unique<ObjectBase>(assembly));
	}

	ObjectBase &AttachmentNode::attach(const ObjectBase &instance)
	{
		return _attachOwned(std::make_unique<ObjectBase>(instance));
	}

	ObjectBase &AttachmentNode::attach(ObjectBase &&instance)
	{
		for (const ObjectBase *ancestor = &_owner->instance(); ancestor != nullptr;)
		{
			if (ancestor == &instance)
			{
				throw spk::Exception("AttachmentNode cannot attach its own ancestor");
			}
			const AttachmentNode *parent = ancestor->parentAttachment();
			ancestor = parent != nullptr ? &parent->owner().instance() : nullptr;
		}
		return _attachOwned(std::make_unique<ObjectBase>(std::move(instance)));
	}

	ObjectBase AttachmentNode::detach(ObjectBase &instance)
	{
		const auto it = std::ranges::find_if(_bound, [&instance](const auto &entry) {
			return entry.get() == &instance;
		});
		if (it == _bound.end())
		{
			throw spk::Exception("AttachmentNode does not own the requested instance");
		}
		_owner->_removeChild(**it);
		(*it)->_parentAttachment = nullptr;
		(*it)->_invalidateTransform();
		ObjectBase detached(std::move(**it));
		_bound.erase(it);
		_owner->instance()._notifyEdition();
		return detached;
	}
}
