#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "geometry/intersection.hpp"
#include "geometry/triangle_mesh.hpp"

namespace spk::Geometry
{
	// Immutable local-space triangle BVH. Cooking is explicit and independent
	// of shadow rendering; an instance transform never rebuilds this index.
	class TriangleMeshIndex final
	{
	public:
		struct RayHit
		{
			RayIntersection intersection{RayIntersection::Status::Miss};
			std::optional<std::size_t> triangle;
			bool complete = true;
			std::size_t visitedNodes = 0;
			std::size_t testedTriangles = 0;
		};

	private:
		struct Node
		{
			AxisAlignedBox bounds;
			std::size_t first = 0;
			std::size_t count = 0;
			std::size_t left = 0;
			std::size_t right = 0;
		};

		struct BuildItem
		{
			AxisAlignedBox bounds;
			Vector center;
			std::size_t triangle;
		};

		TriangleMesh _mesh;
		std::vector<Node> _nodeContainer;
		std::vector<std::size_t> _triangleContainer;

		[[nodiscard]] std::size_t _build(std::vector<BuildItem> &items, std::size_t first, std::size_t count);

	public:
		explicit TriangleMeshIndex(const TriangleMesh &mesh);

		TriangleMeshIndex(const TriangleMeshIndex &) = delete;
		TriangleMeshIndex &operator=(const TriangleMeshIndex &) = delete;

		[[nodiscard]] const TriangleMesh &mesh() const noexcept;
		[[nodiscard]] std::size_t triangleCount() const noexcept;
		[[nodiscard]] std::size_t nodeCount() const noexcept;
		[[nodiscard]] std::size_t allocatedBytes() const noexcept;
		[[nodiscard]] Triangle triangle(std::size_t index) const;
		[[nodiscard]] RayHit raycast(const Ray &ray) const;

		// Clears and reuses caller-owned output. These are broad-phase
		// candidates, not a certificate of triangle/shape intersection.
		void candidateTriangles(const AxisAlignedBox &bounds, std::vector<std::size_t> &output) const;
	};
}
