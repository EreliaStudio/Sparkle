#pragma once

#include <optional>

#include "collision/collider.hpp"

namespace spk
{
	class MeshCollider final : public Collider
	{
	private:
		std::optional<Geometry::MeshBVH> _mesh;

	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override;
		void _collectContactShapes(std::vector<ContactShape> &shapes) const override;

	public:
		explicit MeshCollider(const std::string &name = "Mesh collider");

		void bind(Geometry::MeshBVH mesh);
		void unbind();
		[[nodiscard]] bool hasGeometry() const noexcept override;
	};
}
