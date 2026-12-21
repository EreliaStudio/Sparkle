#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "contract/contract_provider.hpp"
#include "simulation/model3d/blueprint.hpp"

namespace spk::Model3D
{
	class Attachable
	{
		friend class AttachmentNode;
		friend class ObjectBase;

	private:
		Attachable *_structuralParent;
		AttachmentNode *_parentAttachment;
		std::vector<const Attachable *> _children;
		mutable CachedData<Matrix4x4> _globalTransform;

		[[nodiscard]] Matrix4x4 _calculateGlobalTransform() const;

	protected:
		explicit Attachable(Attachable *structuralParent = nullptr, AttachmentNode *parentAttachment = nullptr);
		void _addChild(Attachable &child);
		void _removeChild(Attachable &child);
		void _invalidateTransform() const;
		[[nodiscard]] virtual const Matrix4x4 &_localTransform() const noexcept = 0;

	public:
		virtual ~Attachable() = default;

		Attachable(const Attachable &) = delete;
		Attachable &operator=(const Attachable &) = delete;
		Attachable(Attachable &&) = delete;
		Attachable &operator=(Attachable &&) = delete;

		[[nodiscard]] AttachmentNode *parentAttachment() noexcept;
		[[nodiscard]] const AttachmentNode *parentAttachment() const noexcept;
		[[nodiscard]] const std::vector<const Attachable *> &children() const noexcept;
		[[nodiscard]] const Matrix4x4 &globalTransform() const;
	};

	class ObjectBase : public Attachable
	{
	public:
		class ElementNode;
		using AttachmentNode = ::spk::Model3D::AttachmentNode;
		using OnEditionContractProvider = ContractProvider<>;
		using OnEditionContract = OnEditionContractProvider::Contract;
		using OnDestructionContract = ContractProvider<>::Contract;

	private:
		friend class ::spk::Model3D::AttachmentNode;
		struct Data;
		std::unique_ptr<Data> _data;
		mutable OnEditionContractProvider _onEdition;
		mutable ContractProvider<> _onDestruction;

		void _notifyEdition();

		static void _copyPose(ElementNode &target, const ElementNode &source);
		void _adopt(ObjectBase &source) noexcept;
		[[nodiscard]] const Matrix4x4 &_localTransform() const noexcept override;

	public:
		explicit ObjectBase(Blueprint assembly);
		~ObjectBase();

		ObjectBase(const ObjectBase &other);
		ObjectBase &operator=(const ObjectBase &other);
		ObjectBase(ObjectBase &&other);
		ObjectBase &operator=(ObjectBase &&other);

		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionContractProvider::callback_type callback) const;
		[[nodiscard]] OnDestructionContract subscribeToDestruction(ContractProvider<>::callback_type callback) const;
		[[nodiscard]] const Blueprint &blueprint() const;
		[[nodiscard]] ElementNode &root();
		[[nodiscard]] const ElementNode &root() const;
		[[nodiscard]] ElementNode &element(const std::string &name);
		[[nodiscard]] const ElementNode &element(const std::string &name) const;
		[[nodiscard]] AttachmentNode &attachment(const std::string &elementName, const std::string &attachmentName);
		[[nodiscard]] const AttachmentNode &attachment(const std::string &elementName, const std::string &attachmentName) const;
	};

	class AttachmentNode
	{
		friend class ObjectBase;

	private:
		ObjectBase::ElementNode *_owner;
		const Blueprint::Element::AttachmentPoint *_definition;
		Quaternion _rotation{};
		Vector3 _scale{1.0f, 1.0f, 1.0f};
		Matrix4x4 _rotationMatrix = Matrix4x4::identity();
		Matrix4x4 _transform = Matrix4x4::identity();
		std::vector<std::unique_ptr<ObjectBase>> _bound;

		void _refreshTransform();
		ObjectBase &_attachOwned(std::unique_ptr<ObjectBase> instance);

	public:
		AttachmentNode(ObjectBase::ElementNode &owner, const Blueprint::Element::AttachmentPoint &definition);
		~AttachmentNode();

		AttachmentNode(const AttachmentNode &) = delete;
		AttachmentNode &operator=(const AttachmentNode &) = delete;
		AttachmentNode(AttachmentNode &&) = delete;
		AttachmentNode &operator=(AttachmentNode &&) = delete;

		[[nodiscard]] const Blueprint::Element::AttachmentPoint &definition() const noexcept;
		[[nodiscard]] ObjectBase::ElementNode &owner() noexcept;
		[[nodiscard]] const ObjectBase::ElementNode &owner() const noexcept;
		[[nodiscard]] const Quaternion &rotation() const noexcept;
		[[nodiscard]] const Vector3 &scale() const noexcept;
		[[nodiscard]] const Matrix4x4 &rotationMatrix() const noexcept;
		[[nodiscard]] const Matrix4x4 &transform() const noexcept;

		void setRotation(const Quaternion &rotation);
		void setRotation(const Vector3 &euler);
		void rotate(const Quaternion &rotation);
		void rotate(const Vector3 &euler);
		void setScale(const Vector3 &scale);

		[[nodiscard]] std::size_t attachedCount() const noexcept;
		ObjectBase &attach(const Blueprint &assembly);
		ObjectBase &attach(const ObjectBase &instance);
		ObjectBase &attach(ObjectBase &&instance);
		[[nodiscard]] ObjectBase detach(ObjectBase &instance);
	};

	class ObjectBase::ElementNode : public Attachable
	{
		friend class ObjectBase;
		friend class ::spk::Model3D::AttachmentNode;

	private:
		inline static std::atomic_uint64_t _nextCollisionIdentity{1};
		const std::uint64_t _collisionIdentity = _nextCollisionIdentity.fetch_add(1, std::memory_order_relaxed);
		const Blueprint::Element *_definition;
		Vector3 _translation{};
		Vector3 _scale{1.0f, 1.0f, 1.0f};
		Matrix4x4 _localMatrix = Matrix4x4::identity();
		ObjectBase::Data *_instanceData;
		std::vector<std::unique_ptr<ElementNode>> _ownedChildren;
		std::vector<std::unique_ptr<AttachmentNode>> _attachments;

		[[nodiscard]] const Matrix4x4 &_localTransform() const noexcept override;
		void _refreshTransform();

	public:
		ElementNode(ObjectBase::Data &instanceData, const Blueprint::Element &definition, Attachable *structuralParent, AttachmentNode *parentAttachment);
		~ElementNode();

		ElementNode(const ElementNode &) = delete;
		ElementNode &operator=(const ElementNode &) = delete;
		ElementNode(ElementNode &&) = delete;
		ElementNode &operator=(ElementNode &&) = delete;

		[[nodiscard]] std::uint64_t collisionIdentity() const noexcept
		{
			return _collisionIdentity;
		}

		[[nodiscard]] const Blueprint::Element &definition() const noexcept;
		[[nodiscard]] const Vector3 &translation() const noexcept;
		void setTranslation(const Vector3 &translation);
		[[nodiscard]] const Vector3 &scale() const noexcept;
		void setScale(const Vector3 &scale);
		[[nodiscard]] ObjectBase &instance() noexcept;
		[[nodiscard]] const ObjectBase &instance() const noexcept;
		[[nodiscard]] AttachmentNode &attachment(const std::string &name);
		[[nodiscard]] const AttachmentNode &attachment(const std::string &name) const;
	};

}
