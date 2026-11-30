#include "geometry/triangle_mesh_index.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "exception.hpp"

namespace spk::Geometry
{
	namespace
	{
		[[nodiscard]] bool finite(const Vector &v)
		{
			return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
		}

		[[nodiscard]] Vector minimum(const Vector &a, const Vector &b)
		{
			return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
		}

		[[nodiscard]] Vector maximum(const Vector &a, const Vector &b)
		{
			return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
		}

		[[nodiscard]] AxisAlignedBox boundsOf(const Triangle &triangle)
		{
			return {minimum(minimum(triangle.a, triangle.b), triangle.c), maximum(maximum(triangle.a, triangle.b), triangle.c)};
		}

		[[nodiscard]] bool intersects(const AxisAlignedBox &a, const AxisAlignedBox &b)
		{
			return a.minimum.x <= b.maximum.x && a.maximum.x >= b.minimum.x && a.minimum.y <= b.maximum.y && a.maximum.y >= b.minimum.y && a.minimum.z <= b.maximum.z && a.maximum.z >= b.minimum.z;
		}

		[[nodiscard]] double coordinate(const Vector &point, std::size_t axis)
		{
			switch (axis)
			{
			case 0:
				return point.x;
			case 1:
				return point.y;
			default:
				return point.z;
			}
		}
	}

	TriangleMeshIndex::TriangleMeshIndex(const TriangleMesh &mesh) :
		_mesh(mesh)
	{
		if (_mesh.indexCount() % 3 != 0)
		{
			throw Exception("TriangleMeshIndex requires complete triangle indices");
		}
		for (const auto &vertex : _mesh.vertices())
		{
			if (!finite(vertex))
			{
				throw Exception("TriangleMeshIndex requires finite vertices");
			}
		}
		for (const auto index : _mesh.indices())
		{
			if (index >= _mesh.vertexCount())
			{
				throw Exception("TriangleMeshIndex index is out of bounds");
			}
		}
		const auto count = _mesh.indexCount() / 3;
		if (count == 0)
		{
			return;
		}
		std::vector<BuildItem> items;
		items.reserve(count);
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto bounds = boundsOf(triangle(i));
			items.push_back({bounds, (bounds.minimum + bounds.maximum) * Vector{0.5, 0.5, 0.5}, i});
		}
		// Median splits bound depth. Reserve a useful initial capacity, without
		// requiring an oversized two-node allocation for every triangle.
		_nodeContainer.reserve(count / 2 + 1);
		(void)_build(items, 0, count);
		_triangleContainer.reserve(count);
		for (const auto &item : items)
		{
			_triangleContainer.push_back(item.triangle);
		}
	}

	std::size_t TriangleMeshIndex::_build(std::vector<BuildItem> &items, std::size_t first, std::size_t count)
	{
		auto bounds = items[first].bounds;
		auto centerMin = items[first].center;
		auto centerMax = centerMin;
		for (std::size_t i = first + 1; i < first + count; ++i)
		{
			bounds.minimum = minimum(bounds.minimum, items[i].bounds.minimum);
			bounds.maximum = maximum(bounds.maximum, items[i].bounds.maximum);
			centerMin = minimum(centerMin, items[i].center);
			centerMax = maximum(centerMax, items[i].center);
		}
		const auto index = _nodeContainer.size();
		_nodeContainer.push_back(Node{bounds});
		constexpr std::size_t leafSize = 8;
		if (count <= leafSize)
		{
			_nodeContainer[index].first = first;
			_nodeContainer[index].count = count;
			return index;
		}

		const auto extent = centerMax - centerMin;
		std::size_t axis = 0;
		if (extent.y > extent.x)
		{
			axis = 1;
		}
		if (extent.z > coordinate(extent, axis))
		{
			axis = 2;
		}
		const std::size_t middle = first + count / 2;
		const auto compare = [axis](const BuildItem &a, const BuildItem &b) {
			const auto x = coordinate(a.center, axis);
			const auto y = coordinate(b.center, axis);
			return x == y ? a.triangle < b.triangle : x < y;
		};
		std::nth_element(items.begin() + first, items.begin() + middle, items.begin() + first + count, compare);
		const auto left = _build(items, first, middle - first);
		const auto right = _build(items, middle, first + count - middle);
		_nodeContainer[index].left = left;
		_nodeContainer[index].right = right;
		return index;
	}

	const TriangleMesh &TriangleMeshIndex::mesh() const noexcept
	{
		return _mesh;
	}

	std::size_t TriangleMeshIndex::triangleCount() const noexcept
	{
		return _triangleContainer.size();
	}

	std::size_t TriangleMeshIndex::nodeCount() const noexcept
	{
		return _nodeContainer.size();
	}

	std::size_t TriangleMeshIndex::allocatedBytes() const noexcept
	{
		return _nodeContainer.capacity() * sizeof(Node) + _triangleContainer.capacity() * sizeof(std::size_t);
	}

	Triangle TriangleMeshIndex::triangle(std::size_t index) const
	{
		if (index >= _mesh.indexCount() / 3)
		{
			throw Exception("TriangleMeshIndex triangle is out of bounds");
		}
		const auto vertices = _mesh.vertices();
		const auto indices = _mesh.indices();
		const auto offset = index * 3;
		return {vertices[indices[offset]], vertices[indices[offset + 1]], vertices[indices[offset + 2]]};
	}

	TriangleMeshIndex::RayHit TriangleMeshIndex::raycast(const Ray &ray) const
	{
		using Status = RayIntersection::Status;
		RayHit result;
		if (_nodeContainer.empty())
		{
			return result;
		}
		// Median splitting limits the stack to the number of bits in size_t.
		std::array<std::size_t, std::numeric_limits<std::size_t>::digits + 1> stack{};
		std::size_t count = 1;
		while (count != 0)
		{
			const auto &node = _nodeContainer[stack[--count]];
			++result.visitedNodes;
			const auto broad = RayIntersectionAlgorithm::intersect(ray, node.bounds);
			if (broad.status == Status::Miss)
			{
				continue;
			}
			if (node.count == 0)
			{
				stack[count++] = node.right;
				stack[count++] = node.left;
				continue;
			}
			for (std::size_t i = node.first; i < node.first + node.count; ++i)
			{
				const auto index = _triangleContainer[i];
				const auto candidateTriangle = triangle(index);
				if (RayIntersectionAlgorithm::intersect(ray, boundsOf(candidateTriangle)).status == Status::Miss)
				{
					continue;
				}
				++result.testedTriangles;
				const auto candidate = RayIntersectionAlgorithm::intersect(ray, candidateTriangle);
				if (candidate.status == Status::Hit && (!result.triangle || candidate.distance < result.intersection.distance || (candidate.distance == result.intersection.distance && index < *result.triangle)))
				{
					result.intersection = candidate;
					result.triangle = index;
				}
				else if (candidate.status != Status::Hit && candidate.status != Status::Miss)
				{
					result.complete = false;
				}
			}
		}
		return result;
	}

	void TriangleMeshIndex::candidateTriangles(const AxisAlignedBox &bounds, std::vector<std::size_t> &output) const
	{
		output.clear();
		if (!finite(bounds.minimum) || !finite(bounds.maximum) || bounds.minimum.x > bounds.maximum.x || bounds.minimum.y > bounds.maximum.y || bounds.minimum.z > bounds.maximum.z)
		{
			throw Exception("TriangleMeshIndex query bounds are invalid");
		}
		if (_nodeContainer.empty())
		{
			return;
		}
		std::array<std::size_t, std::numeric_limits<std::size_t>::digits + 1> stack{};
		std::size_t count = 1;
		while (count != 0)
		{
			const auto &node = _nodeContainer[stack[--count]];
			if (!intersects(bounds, node.bounds))
			{
				continue;
			}
			if (node.count == 0)
			{
				stack[count++] = node.right;
				stack[count++] = node.left;
				continue;
			}
			for (std::size_t i = node.first; i < node.first + node.count; ++i)
			{
				const auto index = _triangleContainer[i];
				if (intersects(bounds, boundsOf(triangle(index))))
				{
					output.push_back(index);
				}
			}
		}
		std::sort(output.begin(), output.end());
	}
}
