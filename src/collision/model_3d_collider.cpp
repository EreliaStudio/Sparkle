#include "collision/model_3d_collider.hpp"

#include "mesh_contact.hpp"
#include "primitive_bounds.hpp"

#include <algorithm>

#include <stdexcept>
#include <type_traits>
#include <utility>

namespace
{
	using namespace spk;

	bool hasGeometry(const Model3D::Attachable &node) noexcept
	{
		if (const auto *element = dynamic_cast<const Model3D::ObjectHeadless::ElementNode *>(&node))
		{
			if (std::ranges::any_of(element->definition().collisionGeometries(), MeshContact::hasGeometry))
			{
				return true;
			}
		}
		for (const auto *child : node.children())
		{
			if (hasGeometry(*child))
			{
				return true;
			}
		}
		return false;
	}

	void collectBounds(const Model3DCollider &collider, const Model3D::Attachable &node, std::optional<Geometry::AxisAlignedBox> &result)
	{
		if (const auto *element = dynamic_cast<const Model3D::ObjectHeadless::ElementNode *>(&node))
		{
			for (const auto &geometry : element->definition().collisionGeometries())
			{
				if (!MeshContact::hasGeometry(geometry))
				{
					continue;
				}
				const auto bounds = collider.geometryBoundingBox(*element, geometry);
				result = result ? result->merged(bounds) : bounds;
			}
		}
		for (const auto *child : node.children())
		{
			collectBounds(collider, *child, result);
		}
	}
}

namespace spk
{
	Model3DCollider::Model3DCollider(const std::string &name) :
		Collider(name)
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
		if (model != nullptr)
		{
			next = model->subscribeToEdition([this]() {
				_notifyEdition();
			});
		}
		_modelEdition = std::move(next);
		_model = model;
		_notifyEdition();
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

	void Model3DCollider::_collectContactShapes(std::vector<ContactShape> &shapes) const
	{
		const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		const auto collect = [&](const auto &self, const Model3D::Attachable &current) -> void {
			if (const auto *node = dynamic_cast<const Model3D::ObjectHeadless::ElementNode *>(&current))
			{
				const auto &geometries = node->definition().collisionGeometries();
				for (std::size_t i = 0; i < geometries.size(); ++i)
				{
					if (!MeshContact::hasGeometry(geometries[i]))
					{
						continue;
					}
					shapes.push_back({_participant(node->collisionIdentity(), node->definition().name(), i), geometryBoundingBox(*node, geometries[i]), geometries[i], world * node->globalTransform()});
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
	}

	const Model3D::ObjectHeadless *Model3DCollider::model() const noexcept
	{
		return _model;
	}

	bool Model3DCollider::hasGeometry() const noexcept
	{
		return _model != nullptr && ::hasGeometry(*_model);
	}

	Geometry::AxisAlignedBox Model3DCollider::geometryBoundingBox(const Model3D::ObjectHeadless::ElementNode &element, const CollisionGeometry::Shape &geometry) const
	{
		const auto world = (owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix()) * element.globalTransform();
		const auto compute = [&](const auto &shape) {
			using TShape = std::decay_t<decltype(shape)>;
			if constexpr (std::is_same_v<TShape, CollisionGeometry::Box>)
			{
				return PrimitiveBounds::box(world, shape.center, shape.size);
			}
			else if constexpr (std::is_same_v<TShape, CollisionGeometry::Sphere>)
			{
				return PrimitiveBounds::sphere(world, shape.center, shape.radius);
			}
			else if constexpr (std::is_same_v<TShape, CollisionGeometry::Capsule>)
			{
				return PrimitiveBounds::capsule(world, shape.center, shape.radius, shape.halfSegmentLength);
			}
			else
			{
				if (shape.indexCount() == 0)
				{
					throw std::logic_error("An empty mesh has no collision bounds");
				}
				return MeshContact::worldBounds(shape.bounds(), world);
			}
		};
		return std::visit(compute, geometry);
	}

	Geometry::AxisAlignedBox Model3DCollider::_computeBoundingBox() const
	{
		std::optional<Geometry::AxisAlignedBox> result;
		if (_model != nullptr)
		{
			collectBounds(*this, *_model, result);
		}
		if (!result)
		{
			throw std::logic_error("An empty Model3DCollider has no bounding box");
		}
		return *result;
	}
}
