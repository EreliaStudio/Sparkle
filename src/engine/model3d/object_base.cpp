#include "engine/model3d/object_base.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/base/exception.hpp"

namespace spk::Model3D
{
	struct ObjectBase::Data
	{
		ObjectBase *owner;
		Blueprint assembly;
		std::unique_ptr<ElementNode> root;
		std::unordered_map<std::string, ElementNode *> elements;

		explicit Data(ObjectBase &instance, Blueprint definition) :
			owner(&instance),
			assembly(std::move(definition))
		{
			root = std::make_unique<ElementNode>(*this, assembly.root(), &instance, nullptr);
			_register(*root);
		}

		void _register(ElementNode &node)
		{
			elements.emplace(node.definition().name(), &node);
			for (const auto &child : node._ownedChildren)
			{
				_register(*child);
			}
		}
	};

	Attachable::Attachable(Attachable *structuralParent, AttachmentNode *parentAttachment) :
		_structuralParent(structuralParent),
		_parentAttachment(parentAttachment),
		_globalTransform([this]() {
			return _calculateGlobalTransform();
		})
	{
	}

	Matrix4x4 Attachable::_calculateGlobalTransform() const
	{
		if (_parentAttachment != nullptr)
		{
			return _parentAttachment->owner().globalTransform() *
				   _parentAttachment->transform() * _localTransform();
		}
		if (_structuralParent != nullptr)
		{
			return _structuralParent->globalTransform() * _localTransform();
		}
		return _localTransform();
	}

	void Attachable::_addChild(Attachable &child)
	{
		_children.push_back(&child);
	}

	void Attachable::_removeChild(Attachable &child)
	{
		std::erase(_children, &child);
	}

	void Attachable::_invalidateTransform() const
	{
		_globalTransform.invalidate();
		for (const Attachable *child : _children)
		{
			child->_invalidateTransform();
		}
	}

	AttachmentNode *Attachable::parentAttachment() noexcept
	{
		return _parentAttachment;
	}

	const AttachmentNode *Attachable::parentAttachment() const noexcept
	{
		return _parentAttachment;
	}

	const std::vector<const Attachable *> &Attachable::children() const noexcept
	{
		return _children;
	}

	const Matrix4x4 &Attachable::globalTransform() const
	{
		return _globalTransform.get();
	}

	ObjectBase::ObjectBase(Blueprint assembly) :
		_data(std::make_unique<Data>(*this, std::move(assembly)))
	{
		_addChild(*_data->root);
	}

	ObjectBase::~ObjectBase()
	{
		try
		{
			_onDestruction.triggerAll();
		} catch (...)
		{
			logException(std::current_exception(), "Model destruction notification failed");
		}
	}

	ObjectBase::OnEditionContract ObjectBase::subscribeToEdition(OnEditionContractProvider::callback_type callback) const
	{
		return _onEdition.subscribe(std::move(callback));
	}

	ObjectBase::OnDestructionContract ObjectBase::subscribeToDestruction(ContractProvider<>::callback_type callback) const
	{
		return _onDestruction.subscribe(std::move(callback));
	}

	void ObjectBase::_notifyEdition()
	{
		if (parentAttachment() != nullptr)
		{
			parentAttachment()->owner().instance()._notifyEdition();
		}
		_onEdition.triggerAll();
	}

	void ObjectBase::_copyPose(ElementNode &target, const ElementNode &source)
	{
		for (std::size_t i = 0; i < source._attachments.size(); ++i)
		{
			auto &destination = *target._attachments[i];
			const auto &origin = *source._attachments[i];
			destination._rotation = origin._rotation;
			destination._scale = origin._scale;
			destination._rotationMatrix = origin._rotationMatrix;
			destination._transform = origin._transform;
		}
		target.setTranslation(source.translation());
		target.setScale(source.scale());
		target._invalidateTransform();
		for (const Attachable *child : source.children())
		{
			if (const auto *bound = dynamic_cast<const ObjectBase *>(child))
			{
				const std::string &name = bound->parentAttachment()->definition().name();
				target.attachment(name).attach(*bound);
			}
		}
		for (std::size_t i = 0; i < source._ownedChildren.size(); ++i)
		{
			_copyPose(*target._ownedChildren[i], *source._ownedChildren[i]);
		}
	}

	ObjectBase::ObjectBase(const ObjectBase &other) :
		ObjectBase(other.blueprint())
	{
		_copyPose(root(), other.root());
	}

	void ObjectBase::_adopt(ObjectBase &source) noexcept
	{
		_data = std::move(source._data);
		_children.swap(source._children);
		source._children.clear();
		if (_data != nullptr)
		{
			_data->owner = this;
			_data->root->_structuralParent = this;
		}
	}

	ObjectBase &ObjectBase::operator=(const ObjectBase &other)
	{
		if (this != &other)
		{
			ObjectBase copy(other);
			_adopt(copy);
			_invalidateTransform();
			_notifyEdition();
		}
		return *this;
	}

	ObjectBase::ObjectBase(ObjectBase &&other)
	{
		if (other._data == nullptr)
		{
			throw spk::Exception("Cannot move an already moved-from ObjectBase");
		}
		if (other.parentAttachment() != nullptr)
		{
			throw spk::Exception("Cannot move an attached ObjectBase; detach it first");
		}
		_adopt(other);
	}

	ObjectBase &ObjectBase::operator=(ObjectBase &&other)
	{
		if (this == &other)
		{
			return *this;
		}
		if (other._data == nullptr)
		{
			throw spk::Exception("Cannot move an already moved-from ObjectBase");
		}
		if (other.parentAttachment() != nullptr)
		{
			throw spk::Exception("Cannot move an attached ObjectBase; detach it first");
		}
		for (const ObjectBase *ancestor = this; ancestor->parentAttachment() != nullptr;)
		{
			ancestor = &ancestor->parentAttachment()->owner().instance();
			if (ancestor == &other)
			{
				throw spk::Exception("Cannot move an ancestor into its own attached descendant");
			}
		}
		_adopt(other);
		_invalidateTransform();
		_notifyEdition();
		return *this;
	}

	const Matrix4x4 &ObjectBase::_localTransform() const noexcept
	{
		static const Matrix4x4 identity = Matrix4x4::identity();
		return identity;
	}

	const Blueprint &ObjectBase::blueprint() const
	{
		if (_data == nullptr)
		{
			throw spk::Exception("ObjectBase has been moved from");
		}
		return _data->assembly;
	}

	ObjectBase::ElementNode &ObjectBase::root()
	{
		if (_data == nullptr)
		{
			throw spk::Exception("ObjectBase has been moved from");
		}
		return *_data->root;
	}

	const ObjectBase::ElementNode &ObjectBase::root() const
	{
		return const_cast<ObjectBase *>(this)->root();
	}

	ObjectBase::ElementNode &ObjectBase::element(const std::string &name)
	{
		if (_data == nullptr)
		{
			throw spk::Exception("ObjectBase has been moved from");
		}
		const auto it = _data->elements.find(name);
		if (it == _data->elements.end())
		{
			throw spk::Exception("Unknown ObjectBase Element '" + name + "'");
		}
		return *it->second;
	}

	const ObjectBase::ElementNode &ObjectBase::element(const std::string &name) const
	{
		return const_cast<ObjectBase *>(this)->element(name);
	}

	AttachmentNode &ObjectBase::attachment(
		const std::string &elementName, const std::string &attachmentName)
	{
		return element(elementName).attachment(attachmentName);
	}

	const AttachmentNode &ObjectBase::attachment(
		const std::string &elementName, const std::string &attachmentName) const
	{
		return element(elementName).attachment(attachmentName);
	}

	ObjectBase::ElementNode::ElementNode(
		ObjectBase::Data &instanceData, const Blueprint::Element &definition, Attachable *structuralParent, AttachmentNode *parentAttachment) :
		Attachable(structuralParent, parentAttachment),
		_definition(&definition),
		_localMatrix(definition.anchor()),
		_instanceData(&instanceData)
	{
		_attachments.reserve(definition.attachmentPoints().size());
		_ownedChildren.reserve(definition.attachmentPoints().size());
		for (const auto &point : definition.attachmentPoints())
		{
			auto attachment = std::make_unique<AttachmentNode>(*this, point);
			if (const Blueprint::Element *child = point.child())
			{
				auto node = std::make_unique<ElementNode>(instanceData, *child, nullptr, attachment.get());
				_addChild(*node);
				_ownedChildren.push_back(std::move(node));
			}
			_attachments.push_back(std::move(attachment));
		}
	}

	ObjectBase::ElementNode::~ElementNode() = default;

	const Matrix4x4 &ObjectBase::ElementNode::_localTransform() const noexcept
	{
		return _localMatrix;
	}

	const Vector3 &ObjectBase::ElementNode::translation() const noexcept
	{
		return _translation;
	}

	void ObjectBase::ElementNode::setTranslation(const Vector3 &translation)
	{
		if (!std::isfinite(translation.x) || !std::isfinite(translation.y) || !std::isfinite(translation.z))
		{
			throw spk::Exception("Model3D translation must be finite");
		}
		if (_translation == translation)
		{
			return;
		}
		_translation = translation;
		_refreshTransform();
	}

	void ObjectBase::ElementNode::_refreshTransform()
	{
		_localMatrix = _definition->anchor() * Matrix4x4::translation(_translation) * Matrix4x4::scale(_scale);
		_invalidateTransform();
		instance()._notifyEdition();
	}

	const Vector3 &ObjectBase::ElementNode::scale() const noexcept
	{
		return _scale;
	}

	void ObjectBase::ElementNode::setScale(const Vector3 &scale)
	{
		if (!std::isfinite(scale.x) || !std::isfinite(scale.y) || !std::isfinite(scale.z) ||
			scale.x <= 0.0f || scale.y <= 0.0f || scale.z <= 0.0f)
		{
			throw spk::Exception("Model3D scale must be finite and strictly positive");
		}
		if (_scale == scale)
		{
			return;
		}
		_scale = scale;
		_refreshTransform();
	}

	const Blueprint::Element &ObjectBase::ElementNode::definition() const noexcept
	{
		return *_definition;
	}

	ObjectBase &ObjectBase::ElementNode::instance() noexcept
	{
		return *_instanceData->owner;
	}

	const ObjectBase &ObjectBase::ElementNode::instance() const noexcept
	{
		return *_instanceData->owner;
	}

	AttachmentNode &ObjectBase::ElementNode::attachment(const std::string &name)
	{
		const auto it = std::ranges::find_if(_attachments, [&name](const auto &node) {
			return node->definition().name() == name;
		});
		if (it == _attachments.end())
		{
			throw spk::Exception("Unknown ObjectBase AttachmentNode '" + name + "'");
		}
		return **it;
	}

	const AttachmentNode &ObjectBase::ElementNode::attachment(const std::string &name) const
	{
		return const_cast<ElementNode *>(this)->attachment(name);
	}
}
