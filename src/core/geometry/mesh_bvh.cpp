#include "core/geometry/mesh_bvh.hpp"

#include <algorithm>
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

	MeshBVH::Data::Data(Mesh source, std::size_t trianglePerLeaf) :
		mesh(std::move(source))
	{
		const auto count = mesh.indexCount() / 3;
		const bool buildHierarchy = count > DirectThreshold;
		std::vector<AxisAlignedBox> boxes;
		if (buildHierarchy)
		{
			boxes.reserve(count);
			for (std::size_t i = 0; i < count; ++i)
			{
				boxes.push_back(_triangleBounds(_triangle(mesh, i)));
			}
			order.resize(count);
			std::iota(order.begin(), order.end(), std::size_t{0});
			build(boxes, 0, count, trianglePerLeaf);
		}
	}

	Mesh MeshBVH::prepare(Mesh mesh)
	{
		if (mesh.indexCount() == 0 || mesh._collisionIndex)
		{
			return mesh;
		}
		const std::lock_guard lock(mesh._bounds->collisionMutex);
		auto index = mesh._bounds->collisionIndex.lock();
		if (!index)
		{
			Builder builder;
			builder.setMesh(mesh);
			index = std::make_shared<const MeshBVH>(std::move(builder).build());
			mesh._bounds->collisionIndex = index;
		}
		mesh._collisionIndex = std::move(index);
		return mesh;
	}

	Mesh MeshBVH::prepare(MeshBVH mesh)
	{
		if (mesh.triangleCount() == 0)
		{
			return {};
		}
		auto source = mesh.mesh();
		source._collisionIndex = std::make_shared<const MeshBVH>(std::move(mesh));
		return source;
	}

	MeshBVH::MeshBVH(Mesh mesh, std::size_t trianglePerLeaf) :
		_data(std::make_shared<const Data>(std::move(mesh), trianglePerLeaf))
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
		MeshBVH result(*_mesh, _trianglePerLeaf);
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

	const AxisAlignedBox &MeshBVH::boundingBox() const
	{
		return _data->mesh.bounds();
	}

	MeshBVH::Triangle MeshBVH::triangle(std::size_t index) const
	{
		if (index >= triangleCount())
		{
			throw std::out_of_range("MeshBVH triangle index out of range");
		}
		return _triangle(_data->mesh, index);
	}

	MeshBVH::Triangle MeshBVH::_triangle(const Mesh &mesh, std::size_t index)
	{
		const auto vertices = mesh.vertices();
		const auto indices = mesh.indices();
		const auto first = index * 3;
		return {vertices[indices[first]], vertices[indices[first + 1]], vertices[indices[first + 2]]};
	}
}
