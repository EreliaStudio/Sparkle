#pragma once

#include "collision/collider.hpp"

namespace spk
{
	class MeshCollider final : public Collider
	{
	private:
		TriangleMesh _mesh;

		[[nodiscard]] Shape _captureShape() const override
		{
			return _mesh;
		}

	public:
		explicit MeshCollider(const std::string &name = "Mesh collider") :
			Collider(name)
		{
		}

		[[nodiscard]] const TriangleMesh &mesh() const noexcept
		{
			return _mesh;
		}

		void bind(const TriangleMesh &mesh)
		{
			if (mesh.indexCount() % 3 != 0)
			{
				throw Exception("MeshCollider requires complete triangle indices");
			}
			for (const auto &vertex : mesh.vertices())
			{
				if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y) || !std::isfinite(vertex.z))
				{
					throw Exception("MeshCollider vertices must be finite");
				}
			}
			for (const auto index : mesh.indices())
			{
				if (index >= mesh.vertexCount())
				{
					throw Exception("MeshCollider index is out of bounds");
				}
			}
			_mesh = mesh;
			_notifyEdition();
		}

		void unbind()
		{
			_mesh = TriangleMesh{};
			_notifyEdition();
		}
	};
}
