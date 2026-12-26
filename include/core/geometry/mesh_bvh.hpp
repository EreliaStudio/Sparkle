#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

#include "core/geometry/axis_aligned_box.hpp"
#include "core/geometry/constants.hpp"
#include "core/geometry/geometric_mesh.hpp"

namespace spk::MeshContact
{
	struct Traversal;
}

namespace spk::Geometry
{
	class MeshBVH final
	{
	public:
		using Triangle = std::array<Vector3, 3>;

	private:
		friend struct spk::MeshContact::Traversal;

		static constexpr std::size_t DirectThreshold = ::spk::Geometry::Constants::MeshBVHDirectThreshold;
		static constexpr std::size_t DefaultTrianglePerLeaf = ::spk::Geometry::Constants::MeshBVHDefaultTrianglesPerLeaf;

		struct Node
		{
			AxisAlignedBox bounds;
			std::size_t first;
			std::size_t count;
		};

		struct Data
		{
			Mesh mesh;
			std::vector<std::size_t> order;
			std::vector<Node> nodes;

			Data(Mesh source, std::size_t trianglePerLeaf);
			void build(const std::vector<AxisAlignedBox> &boxes, std::size_t first, std::size_t count, std::size_t trianglePerLeaf);
		};

		std::shared_ptr<const Data> _data;

		explicit MeshBVH(Mesh mesh, std::size_t trianglePerLeaf);

		[[nodiscard]] static AxisAlignedBox _triangleBounds(const Triangle &triangle) noexcept;
		[[nodiscard]] static Triangle _triangle(const Mesh &mesh, std::size_t index);

		template <typename TVisitor>
		static bool _visitTriangle(const Data &data, std::size_t index, const AxisAlignedBox &bounds, TVisitor &visitor)
		{
			const auto value = _triangle(data.mesh, index);
			return !_triangleBounds(value).overlaps(bounds) || std::invoke(visitor, index, value);
		}

		template <typename TVisitor>
		static bool _queryNode(const Data &data, std::size_t index, const AxisAlignedBox &bounds, TVisitor &visitor)
		{
			const auto &node = data.nodes[index];
			if (!node.bounds.overlaps(bounds))
			{
				return true;
			}
			if (node.count == 0)
			{
				return _queryNode(data, index + 1, bounds, visitor) && _queryNode(data, node.first, bounds, visitor);
			}
			for (std::size_t i = node.first; i < node.first + node.count; ++i)
			{
				if (!_visitTriangle(data, data.order[i], bounds, visitor))
				{
					return false;
				}
			}
			return true;
		}

	public:
		class Builder
		{
		private:
			std::optional<Mesh> _mesh;
			std::size_t _trianglePerLeaf = DefaultTrianglePerLeaf;
			bool _consumed = false;

			void _check() const;

		public:
			void setMesh(Mesh mesh);
			void setTrianglePerLeaf(std::size_t trianglePerLeaf);
			[[nodiscard]] MeshBVH build() &&;
		};

		MeshBVH(const MeshBVH &) = default;
		MeshBVH &operator=(const MeshBVH &) = default;

		[[nodiscard]] static Mesh prepare(Mesh mesh);
		[[nodiscard]] static Mesh prepare(MeshBVH mesh);

		[[nodiscard]] const Mesh &mesh() const noexcept;

		[[nodiscard]] std::size_t triangleCount() const noexcept;

		[[nodiscard]] const AxisAlignedBox &boundingBox() const;

		[[nodiscard]] Triangle triangle(std::size_t index) const;

		template <typename TVisitor>
		bool query(const AxisAlignedBox &bounds, TVisitor &&visitor) const
		{
			if (!bounds.isValid())
			{
				throw std::invalid_argument("MeshBVH query requires valid bounds");
			}
			const auto data = _data;
			const auto count = data->mesh.indexCount() / 3;
			if (count == 0 || !data->mesh.bounds().overlaps(bounds))
			{
				return true;
			}
			if (!data->nodes.empty())
			{
				return _queryNode(*data, 0, bounds, visitor);
			}
			for (std::size_t i = 0; i < count; ++i)
			{
				if (!_visitTriangle(*data, i, bounds, visitor))
				{
					return false;
				}
			}
			return true;
		}
	};
}
