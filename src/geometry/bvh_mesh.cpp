#include "geometry/bvh_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace spk
{
	Geometry::AxisAlignedBox BVHMesh::_triangleBounds(const Triangle &triangle) noexcept
	{
		Geometry::AxisAlignedBox bounds{triangle[0], triangle[0]};
		for (const auto &point : triangle)
		{
			bounds = bounds.merged({point, point});
		}
		return bounds;
	}

	void BVHMesh::_build(const std::vector<Geometry::AxisAlignedBox> &boxes, std::size_t first, std::size_t count)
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

	BVHMesh::BVHMesh(Geometry::Mesh mesh, Traversal traversal) :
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

	const Geometry::Mesh &BVHMesh::mesh() const noexcept
	{
		return _mesh;
	}

	std::size_t BVHMesh::triangleCount() const noexcept
	{
		return _mesh.indexCount() / 3;
	}

	bool BVHMesh::hasHierarchy() const noexcept
	{
		return !_nodes.empty();
	}

	std::size_t BVHMesh::accelerationBytes() const noexcept
	{
		return _nodes.capacity() * sizeof(Node) + _order.capacity() * sizeof(std::size_t);
	}

	const Geometry::AxisAlignedBox &BVHMesh::boundingBox() const noexcept
	{
		return _bounds;
	}

	BVHMesh::Triangle BVHMesh::triangle(std::size_t index) const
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
		return {vertices[indices[first]], vertices[indices[first + 1]], vertices[indices[first + 2]]};
	}
}
