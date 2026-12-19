#include "engine/collision/model_3d_collider.hpp"

#include <stdexcept>
#include <utility>

#include "mesh_contact.hpp"

namespace spk
{
	Model3DCollider::Model3DCollider(const std::string &name) :
		CompositeCollider(name)
	{
	}

	void Model3DCollider::bind(const Model3D::ObjectHeadless *model)
	{
		if (_model == model)
		{
			return;
		}
		if (model != nullptr && model->parentAttachment() != nullptr)
		{
			throw std::invalid_argument("Model3DCollider requires a root model");
		}
		Model3D::ObjectHeadless::OnEditionContract next;
		Model3D::ObjectHeadless::OnDestructionContract destruction;
		if (model != nullptr)
		{
			next = model->subscribeToEdition([this]() {
				_synchronizeModel();
			});
			destruction = model->subscribeToDestruction([this]() {
				unbind();
			});
		}
		_modelEdition = std::move(next);
		_modelDestruction = std::move(destruction);
		_model = model;
		_synchronizeModel();
	}

	void Model3DCollider::unbind()
	{
		bind(nullptr);
	}

	Collider::ElementContacts Model3DCollider::element(const std::string &name)
	{
		if (_model == nullptr)
		{
			throw std::logic_error("Model3DCollider is not bound");
		}
		return element(_model->element(name));
	}

	Collider::ElementContacts Model3DCollider::element(const Model3D::ObjectHeadless::ElementNode &node)
	{
		const auto contains = [&](const auto &self, const Model3D::Attachable &current) -> bool {
			if (&current == &node)
			{
				return true;
			}
			for (const auto *child : current.children())
			{
				if (self(self, *child))
				{
					return true;
				}
			}
			return false;
		};
		if (_model == nullptr || !contains(contains, *_model))
		{
			throw std::invalid_argument("Element does not belong to this model collider");
		}
		return ElementContacts(*this, node.collisionIdentity());
	}

	void Model3DCollider::_synchronizeModel()
	{
		std::vector<ModelPart> parts;
		const auto collect = [&](const auto &self, const Model3D::Attachable &current) -> void {
			if (const auto *node = dynamic_cast<const Model3D::ObjectHeadless::ElementNode *>(&current))
			{
				const auto &meshes = node->definition().collisionGeometries();
				for (std::size_t i = 0; i < meshes.size(); ++i)
				{
					parts.push_back({meshes[i], node->globalTransform(), node->collisionIdentity(), node->definition().name(), i});
				}
			}
			for (const auto *child : current.children())
			{
				self(self, *child);
			}
		};
		if (_model != nullptr)
		{
			collect(collect, *_model);
		}
		_replaceModelParts(std::move(parts));
	}

	const Model3D::ObjectHeadless *Model3DCollider::model() const noexcept
	{
		return _model;
	}

	Geometry::AxisAlignedBox Model3DCollider::geometryBoundingBox(const Model3D::ObjectHeadless::ElementNode &element, const Geometry::Mesh &geometry) const
	{
		if (geometry.indexCount() == 0)
		{
			throw std::logic_error("An empty mesh has no collision bounds");
		}
		const auto world = (owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix()) * element.globalTransform();
		return MeshContact::worldBounds(geometry.bounds(), world);
	}
}
