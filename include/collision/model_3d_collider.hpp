#pragma once

#include "collision/collider.hpp"
#include "model3d/object_headless.hpp"

namespace spk
{
	class Model3DCollider final : public Collider
	{
	private:
		const Model3D::ObjectHeadless *_model = nullptr;
		Model3D::ObjectHeadless::OnEditionContract _modelEdition;

	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override;
		void _collectContactShapes(std::vector<ContactShape> &shapes) const override;

	public:
		explicit Model3DCollider(const std::string &name = "Model 3D collider");

		// Borrows a root model. Keep it alive and at a stable address until unbound.
		void bind(const Model3D::ObjectHeadless *model);
		[[nodiscard]] const Model3D::ObjectHeadless *model() const noexcept;
		[[nodiscard]] ElementContacts element(const std::string &name);
		[[nodiscard]] ElementContacts element(const Model3D::ObjectHeadless::ElementNode &node);
		[[nodiscard]] bool hasGeometry() const noexcept override;
		[[nodiscard]] Geometry::AxisAlignedBox geometryBoundingBox(const Model3D::ObjectHeadless::ElementNode &element, const CollisionGeometry::Shape &geometry) const;
	};
}
