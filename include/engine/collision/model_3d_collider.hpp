#pragma once

#include "engine/collision/composite_collider.hpp"
#include "engine/model3d/object_headless.hpp"

namespace spk
{
	class Model3DCollider final : public CompositeCollider
	{
	private:
		const Model3D::ObjectHeadless *_model = nullptr;
		Model3D::ObjectHeadless::OnEditionContract _modelEdition;
		Model3D::ObjectHeadless::OnDestructionContract _modelDestruction;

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
		void bind(const Model3D::ObjectHeadless *model);
		void unbind();
		[[nodiscard]] const Model3D::ObjectHeadless *model() const noexcept;
		[[nodiscard]] ElementContacts element(const std::string &name);
		[[nodiscard]] ElementContacts element(const Model3D::ObjectHeadless::ElementNode &node);
		[[nodiscard]] Geometry::AxisAlignedBox geometryBoundingBox(const Model3D::ObjectHeadless::ElementNode &element, const Geometry::Mesh &geometry) const;
	};
}
