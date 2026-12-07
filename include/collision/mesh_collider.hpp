#pragma once

#include "collision/collider.hpp"

namespace spk
{
	class MeshCollider final : public Collider
	{
	private:
		Geometry::Mesh _mesh;

	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override;
		void _collectContactShapes(std::vector<ContactShape> &shapes) const override;

	public:
		explicit MeshCollider(const std::string &name = "Mesh collider");

		void bind(Geometry::Mesh mesh);
		void bind(Geometry::MeshBVH mesh);
		void unbind();
		[[nodiscard]] const Geometry::Mesh &mesh() const noexcept;
		[[nodiscard]] bool hasGeometry() const noexcept override;
	};
}
