#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <functional>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <vector>

#include "geometry/axis_aligned_box.hpp"
#include "geometry/mesh.hpp"

namespace spk
{
	template <typename TMeshType, std::size_t TNumberOfTriangles = 8>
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
		static constexpr std::size_t TrianglesPerLeaf = TNumberOfTriangles;

	private:
		static_assert(TNumberOfTriangles > 0);
		static constexpr std::size_t LeafCapacity = TNumberOfTriangles;

		struct Node
		{
			Geometry::AxisAlignedBox bounds;
			std::size_t first;
			std::size_t count;
		};

		TMeshType _mesh;
		Geometry::AxisAlignedBox _bounds;
		std::vector<std::size_t> _order;
		std::vector<Node> _nodes;

		[[nodiscard]] static Vector3 _position(const typename TMeshType::Vertex &vertex)
		{
			if constexpr (std::convertible_to<typename TMeshType::Vertex, Vector3>)
			{
				return vertex;
			}
			else
			{
				return vertex.position;
			}
		}

		[[nodiscard]] static Geometry::AxisAlignedBox _triangleBounds(const Triangle &triangle) noexcept
		{
			Geometry::AxisAlignedBox bounds{triangle[0], triangle[0]};
			for (const auto &point : triangle)
			{
				bounds = bounds.merged({point, point});
			}
			return bounds;
		}

		void _build(const std::vector<Geometry::AxisAlignedBox> &boxes, std::size_t first, std::size_t count)
		{
			Geometry::AxisAlignedBox bounds = boxes[_order[first]];
			for (std::size_t i = first + 1; i < first + count; ++i)
			{
				bounds = bounds.merged(boxes[_order[i]]);
			}
			const auto nodeIndex = _nodes.size();
			_nodes.push_back({bounds, first, count});
			if (count <= LeafCapacity)
			{
				return;
			}

			const auto size = bounds.size();
			const auto axis = size.x >= size.y && size.x >= size.z ? 0 : (size.y >= size.z ? 1 : 2);
			const auto coordinate = [axis](const Vector3 &point) {
				return axis == 0 ? point.x : (axis == 1 ? point.y : point.z);
			};
			const auto leftCount = count / 2;
			std::nth_element(_order.begin() + first, _order.begin() + first + leftCount, _order.begin() + first + count, [&](std::size_t a, std::size_t b) {
				const auto ca = coordinate(boxes[a].center());
				const auto cb = coordinate(boxes[b].center());
				return ca == cb ? a < b : ca < cb;
			});
			_build(boxes, first, leftCount);
			const auto right = _nodes.size();
			_build(boxes, first + leftCount, count - leftCount);
			_nodes[nodeIndex].first = right;
			_nodes[nodeIndex].count = 0;
		}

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
		explicit BVHMesh(TMeshType mesh, Traversal traversal = Traversal::Automatic) :
			_mesh(std::move(mesh))
		{
			if (_mesh.indexCount() % 3 != 0)
			{
				throw std::invalid_argument("BVHMesh requires triangle indices");
			}
			const auto count = triangleCount();
			const bool buildHierarchy = count != 0 &&
										(traversal == Traversal::Hierarchy || (traversal == Traversal::Automatic && count > DirectThreshold));
			std::vector<Geometry::AxisAlignedBox> boxes;
			if (buildHierarchy)
			{
				boxes.reserve(count);
			}
			for (std::size_t i = 0; i < count; ++i)
			{
				const auto value = triangle(i);
				for (const auto &point : value)
				{
					if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
					{
						throw std::invalid_argument("BVHMesh requires finite positions");
					}
				}
				const auto box = _triangleBounds(value);
				_bounds = i == 0 ? box : _bounds.merged(box);
				if (buildHierarchy)
				{
					boxes.push_back(box);
				}
			}
			if (buildHierarchy)
			{
				_order.resize(count);
				std::iota(_order.begin(), _order.end(), std::size_t{0});
				_build(boxes, 0, count);
			}
		}

		[[nodiscard]] const TMeshType &mesh() const noexcept
		{
			return _mesh;
		}

		[[nodiscard]] std::size_t triangleCount() const noexcept
		{
			return _mesh.indexCount() / 3;
		}

		[[nodiscard]] bool hasHierarchy() const noexcept
		{
			return !_nodes.empty();
		}

		[[nodiscard]] std::size_t accelerationBytes() const noexcept
		{
			return _nodes.capacity() * sizeof(Node) + _order.capacity() * sizeof(std::size_t);
		}

		[[nodiscard]] const Geometry::AxisAlignedBox &boundingBox() const noexcept
		{
			return _bounds;
		}

		[[nodiscard]] Triangle triangle(std::size_t index) const
		{
			if (index >= triangleCount())
			{
				throw std::out_of_range("BVHMesh triangle index out of range");
			}
			const auto vertices = _mesh.vertices();
			const auto indices = _mesh.indices();
			const auto first = index * 3;
			for (std::size_t i = first; i < first + 3; ++i)
			{
				if (indices[i] >= vertices.size())
				{
					throw std::invalid_argument("BVHMesh vertex index out of range");
				}
			}
			return {_position(vertices[indices[first]]), _position(vertices[indices[first + 1]]), _position(vertices[indices[first + 2]])};
		}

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
