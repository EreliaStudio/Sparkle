#include "geometry/mesh_bvh.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace spk::Geometry
{
	AxisAlignedBox MeshBVH::_triangleBounds(const Triangle &triangle) noexcept
	{
		AxisAlignedBox bounds{triangle[0], triangle[0]};
		for (const auto &point : triangle)
		{
			bounds = bounds.merged({point, point});
		}
		return bounds;
	}

	void MeshBVH::Data::build(const std::vector<AxisAlignedBox> &boxes, std::size_t first, std::size_t count, std::size_t trianglePerLeaf)
	{
		AxisAlignedBox nodeBounds = boxes[order[first]];
		for (std::size_t i = first + 1; i < first + count; ++i)
		{
			nodeBounds = nodeBounds.merged(boxes[order[i]]);
		}
		const auto nodeIndex = nodes.size();
		nodes.push_back({nodeBounds, first, count});
		if (count <= trianglePerLeaf)
		{
			return;
		}

		const auto size = nodeBounds.size();
		const auto axis = size.x >= size.y && size.x >= size.z ? 0 : (size.y >= size.z ? 1 : 2);
		const auto coordinate = [axis](const Vector3 &point) {
			return axis == 0 ? point.x : (axis == 1 ? point.y : point.z);
		};
		const auto leftCount = count / 2;
		std::nth_element(order.begin() + first, order.begin() + first + leftCount, order.begin() + first + count, [&](std::size_t a, std::size_t b) {
			const auto ca = coordinate(boxes[a].center());
			const auto cb = coordinate(boxes[b].center());
			return ca == cb ? a < b : ca < cb;
		});
		build(boxes, first, leftCount, trianglePerLeaf);
		const auto right = nodes.size();
		build(boxes, first + leftCount, count - leftCount, trianglePerLeaf);
		nodes[nodeIndex].first = right;
		nodes[nodeIndex].count = 0;
	}

	MeshBVH::Data::Data(Mesh source, Traversal traversal, std::size_t trianglePerLeaf) :
		mesh(std::move(source))
	{
		if (mesh.indexCount() % 3 != 0)
		{
			throw std::invalid_argument("MeshBVH requires triangle indices");
		}
		const auto count = mesh.indexCount() / 3;
		const bool buildHierarchy = count != 0 &&
									(traversal == Traversal::Hierarchy || (traversal == Traversal::Automatic && count > DirectThreshold));
		std::vector<AxisAlignedBox> boxes;
		if (buildHierarchy)
		{
			boxes.reserve(count);
		}
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto value = _triangle(mesh, i);
			for (const auto &point : value)
			{
				if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
				{
					throw std::invalid_argument("MeshBVH requires finite positions");
				}
			}
			const auto box = _triangleBounds(value);
			bounds = i == 0 ? box : bounds.merged(box);
			if (buildHierarchy)
			{
				boxes.push_back(box);
			}
		}
		if (buildHierarchy)
		{
			order.resize(count);
			std::iota(order.begin(), order.end(), std::size_t{0});
			build(boxes, 0, count, trianglePerLeaf);
		}
	}

	MeshBVH::MeshBVH(Mesh mesh, Traversal traversal, std::size_t trianglePerLeaf) :
		_data(std::make_shared<const Data>(std::move(mesh), traversal, trianglePerLeaf))
	{
	}

	void MeshBVH::Builder::_check() const
	{
		if (_consumed)
		{
			throw std::logic_error("MeshBVH::Builder was already consumed");
		}
	}

	void MeshBVH::Builder::setMesh(Mesh mesh)
	{
		_check();
		_mesh = std::move(mesh);
	}

	void MeshBVH::Builder::setTraversal(Traversal traversal)
	{
		_check();
		if (traversal != Traversal::Automatic && traversal != Traversal::Direct && traversal != Traversal::Hierarchy)
		{
			throw std::invalid_argument("MeshBVH requires a valid traversal policy");
		}
		_traversal = traversal;
	}

	void MeshBVH::Builder::setTrianglePerLeaf(std::size_t trianglePerLeaf)
	{
		_check();
		if (trianglePerLeaf == 0)
		{
			throw std::invalid_argument("MeshBVH triangle count per leaf must be positive");
		}
		_trianglePerLeaf = trianglePerLeaf;
	}

	MeshBVH MeshBVH::Builder::build() &&
	{
		_check();
		if (!_mesh)
		{
			throw std::logic_error("MeshBVH::Builder requires a mesh");
		}
		MeshBVH result(*_mesh, _traversal, _trianglePerLeaf);
		_mesh.reset();
		_consumed = true;
		return result;
	}

	const Mesh &MeshBVH::mesh() const noexcept
	{
		return _data->mesh;
	}

	std::size_t MeshBVH::triangleCount() const noexcept
	{
		return _data->mesh.indexCount() / 3;
	}

	bool MeshBVH::hasHierarchy() const noexcept
	{
		return !_data->nodes.empty();
	}

	std::size_t MeshBVH::accelerationBytes() const noexcept
	{
		return _data->nodes.capacity() * sizeof(Node) + _data->order.capacity() * sizeof(std::size_t);
	}

	const AxisAlignedBox &MeshBVH::boundingBox() const noexcept
	{
		return _data->bounds;
	}

	MeshBVH::Triangle MeshBVH::triangle(std::size_t index) const
	{
		return _triangle(_data->mesh, index);
	}

	MeshBVH::Triangle MeshBVH::_triangle(const Mesh &mesh, std::size_t index)
	{
		if (index >= mesh.indexCount() / 3)
		{
			throw std::out_of_range("MeshBVH triangle index out of range");
		}
		const auto vertices = mesh.vertices();
		const auto indices = mesh.indices();
		const auto first = index * 3;
		for (std::size_t i = first; i < first + 3; ++i)
		{
			if (indices[i] >= vertices.size())
			{
				throw std::invalid_argument("MeshBVH vertex index out of range");
			}
		}
		return {vertices[indices[first]], vertices[indices[first + 1]], vertices[indices[first + 2]]};
	}
}
