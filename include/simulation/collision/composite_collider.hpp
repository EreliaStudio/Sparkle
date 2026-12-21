#pragma once

#include <cstddef>
#include <vector>

#include "simulation/collision/collider.hpp"

namespace spk
{
	// A single spatial leaf with several independently transformed mesh surfaces.
	class CompositeCollider : public Collider
	{
	public:
		using PartId = std::size_t;

	protected:
		struct ModelPart
		{
			Geometry::Mesh mesh;
			Matrix4x4 transform;
			std::uint64_t elementId;
			std::string elementName;
			std::size_t geometryIndex;
		};

		void _replaceModelParts(std::vector<ModelPart> parts);

	private:
		struct Part
		{
			PartId id;
			Geometry::Mesh mesh;
			Matrix4x4 transform;
			std::uint64_t elementId = 0;
			std::string elementName;
			std::size_t geometryIndex = 0;
			mutable Matrix4x4 worldTransform = Matrix4x4::identity();
			mutable std::optional<Geometry::AxisAlignedBox> worldBounds;
		};

		std::vector<Part> _parts;
		PartId _nextPartId = 0;
		mutable std::vector<ContactShape> _worldParts;

		[[nodiscard]] Part &_part(PartId id);
		[[nodiscard]] const Part &_part(PartId id) const;

	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override;
		void _collectContactShapes(std::vector<ContactShape> &shapes) const override;

	public:
		explicit CompositeCollider(const std::string &name = "Composite collider");

		[[nodiscard]] PartId addMesh(Geometry::Mesh mesh, const Matrix4x4 &localTransform = Matrix4x4::identity());
		void setMesh(PartId id, Geometry::Mesh mesh);
		void setTransform(PartId id, const Matrix4x4 &localTransform);
		void removeMesh(PartId id);
		void clear();

		[[nodiscard]] std::size_t meshCount() const noexcept;
		[[nodiscard]] const Geometry::Mesh &mesh(PartId id) const;
		[[nodiscard]] const Matrix4x4 &localTransform(PartId id) const;
		[[nodiscard]] Geometry::AxisAlignedBox meshBoundingBox(PartId id) const;
		[[nodiscard]] bool hasGeometry() const noexcept override;
	};
}
