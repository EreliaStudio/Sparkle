#pragma once

#include "simulation/collision/composite_collider.hpp"
#include "simulation/model3d/object_base.hpp"

namespace spk
{
	class Model3DCollider final : public CompositeCollider
	{
	private:
		const Model3D::ObjectBase *_model = nullptr;
		Model3D::ObjectBase::OnEditionContract _modelEdition;
		Model3D::ObjectBase::OnDestructionContract _modelDestruction;

		void _synchronizeModel();

		// Model parts are maintained by the bound model, not manually edited.
		using CompositeCollider::addMesh;
		using CompositeCollider::clear;
		using CompositeCollider::removeMesh;
		using CompositeCollider::setMesh;
		using CompositeCollider::setTransform;

	public:
		explicit Model3DCollider(const std::string &name = "Model 3D collider");

		// Borrows a root model at a stable address. Destruction unbinds automatically.
		void bind(const Model3D::ObjectBase *model);
		void unbind();
		[[nodiscard]] const Model3D::ObjectBase *model() const noexcept;
		[[nodiscard]] ElementContacts element(const std::string &name);
		[[nodiscard]] ElementContacts element(const Model3D::ObjectBase::ElementNode &node);
		[[nodiscard]] Geometry::AxisAlignedBox geometryBoundingBox(const Model3D::ObjectBase::ElementNode &element, const Geometry::Mesh &geometry) const;
	};
}
