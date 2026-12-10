#pragma once

#include "engine/collision/collider.hpp"

namespace spk
{
	class ChunkCollider final : public Collider
	{
	private:
		Geometry::Mesh _mesh;

	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override;
		void _collectContactShapes(std::vector<ContactShape> &shapes) const override;

	public:
		explicit ChunkCollider(const std::string &name = "Chunk collider");

		void bind(Geometry::Mesh mesh);
		void unbind();
		[[nodiscard]] const Geometry::Mesh &mesh() const noexcept;
		[[nodiscard]] bool hasGeometry() const noexcept override;
	};
}
