#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <vector>

#include "geometry/axis_aligned_box.hpp"
#include "geometry/geometric_mesh.hpp"

namespace spk
{
	class BVHMesh final
	{
	public:
		enum class Traversal
		{
			Automatic,
			Direct,
			Hierarchy
		};

		using Triangle = std::array<Vector3, 3>;
		static constexpr std::size_t DirectThreshold = 32;

	private:
		static constexpr std::size_t LeafCapacity = 8;

		struct Node
		{
			Geometry::AxisAlignedBox bounds;
			std::size_t first;
			std::size_t count;
		};

		Geometry::Mesh _mesh;
		Geometry::AxisAlignedBox _bounds;
		std::vector<std::size_t> _order;
		std::vector<Node> _nodes;

		[[nodiscard]] static Geometry::AxisAlignedBox _triangleBounds(const Triangle &triangle) noexcept;

		void _build(const std::vector<Geometry::AxisAlignedBox> &boxes, std::size_t first, std::size_t count);

		template <typename TVisitor>
		bool _visitTriangle(std::size_t index, const Geometry::AxisAlignedBox &bounds, TVisitor &visitor) const
		{
			const auto value = triangle(index);
			return !_triangleBounds(value).overlaps(bounds) || std::invoke(visitor, index, value);
		}

		template <typename TVisitor>
		bool _queryNode(std::size_t index, const Geometry::AxisAlignedBox &bounds, TVisitor &visitor) const
		{
			const auto &node = _nodes[index];
			if (!node.bounds.overlaps(bounds))
			{
				return true;
			}
			if (node.count == 0)
			{
				return _queryNode(index + 1, bounds, visitor) && _queryNode(node.first, bounds, visitor);
			}
			for (std::size_t i = node.first; i < node.first + node.count; ++i)
			{
				if (!_visitTriangle(_order[i], bounds, visitor))
				{
					return false;
				}
			}
			return true;
		}

	public:
		explicit BVHMesh(Geometry::Mesh mesh, Traversal traversal = Traversal::Automatic);

		[[nodiscard]] const Geometry::Mesh &mesh() const noexcept;

		[[nodiscard]] std::size_t triangleCount() const noexcept;

		[[nodiscard]] bool hasHierarchy() const noexcept;

		[[nodiscard]] std::size_t accelerationBytes() const noexcept;

		[[nodiscard]] const Geometry::AxisAlignedBox &boundingBox() const noexcept;

		[[nodiscard]] Triangle triangle(std::size_t index) const;

		template <typename TVisitor>
		bool query(const Geometry::AxisAlignedBox &bounds, TVisitor &&visitor) const
		{
			if (!bounds.isValid())
			{
				throw std::invalid_argument("BVHMesh query requires valid bounds");
			}
			if (triangleCount() == 0 || !_bounds.overlaps(bounds))
			{
				return true;
			}
			if (hasHierarchy())
			{
				return _queryNode(0, bounds, visitor);
			}
			for (std::size_t i = 0; i < triangleCount(); ++i)
			{
				if (!_visitTriangle(i, bounds, visitor))
				{
					return false;
				}
			}
			return true;
		}
	};
}
