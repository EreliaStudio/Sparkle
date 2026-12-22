#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>

#include "core/base/exception.hpp"
#include "core/geometry/axis_aligned_box.hpp"
#include "core/geometry/mesh.hpp"
#include "core/math/vector3.hpp"

namespace spk::MeshContact
{
	struct Traversal;
}

namespace spk::Geometry
{
	class MeshBVH;

	class Mesh final : public spk::Mesh<spk::Vector3>
	{
	private:
		friend class MeshBVH;
		friend struct spk::MeshContact::Traversal;

		struct BoundsCache
		{
			std::once_flag once;
			AxisAlignedBox value;
			std::mutex collisionMutex;
			std::weak_ptr<const MeshBVH> collisionIndex;
		};
		std::shared_ptr<BoundsCache> _bounds;
		std::shared_ptr<const MeshBVH> _collisionIndex;

	public:
		[[nodiscard]] const AxisAlignedBox &bounds() const
		{
			static const AxisAlignedBox empty{};
			if (!_bounds)
			{
				return empty;
			}
			std::call_once(_bounds->once, [this] {
				const auto vertices = this->vertices();
				if (vertices.empty())
				{
					return;
				}
				auto &value = _bounds->value;
				value.minimum = value.maximum = vertices.front();
				for (const auto &v : vertices)
				{
					value.minimum = {std::min(value.minimum.x, v.x), std::min(value.minimum.y, v.y), std::min(value.minimum.z, v.z)};
					value.maximum = {std::max(value.maximum.x, v.x), std::max(value.maximum.y, v.y), std::max(value.maximum.z, v.z)};
				}
			});
			return _bounds->value;
		}

		class Builder final : public spk::Mesh<spk::Vector3>::Builder<Mesh>
		{
		private:
			void _setupMesh(Mesh &mesh) override
			{
				if (mesh.indexCount() % 3 != 0)
				{
					throw spk::Exception("Geometry mesh requires triangle indices");
				}
				for (const auto &position : mesh.vertices())
				{
					if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
					{
						throw spk::Exception("Geometry mesh position must be finite");
					}
				}
				mesh._bounds = std::make_shared<BoundsCache>();
			}
		};

		template <typename TVertex, typename TExtractor>
			requires std::invocable<TExtractor &, const TVertex &> &&
					 std::convertible_to<std::invoke_result_t<TExtractor &, const TVertex &>, spk::Vector3>
		[[nodiscard]] static Mesh from(const spk::Mesh<TVertex> &source, TExtractor &&extractor)
		{
			Builder builder;
			if (source.vertexCount() == 0 && source.indexCount() == 0)
			{
				return std::move(builder).build();
			}

			const auto vertices = source.vertices();
			const auto indices = source.indices();
			if (indices.size() % 3 != 0)
			{
				throw spk::Exception("Geometry mesh requires triangle indices");
			}
			(void)builder.addGeneratedVertices(vertices.size(), [&](std::size_t index) {
				return static_cast<spk::Vector3>(std::invoke(extractor, vertices[index]));
			});
			for (const auto index : indices)
			{
				if (index >= vertices.size())
				{
					throw spk::Exception("Geometry mesh index is out of bounds");
				}
			}
			builder.addIndices(indices);
			return std::move(builder).build();
		}

		[[nodiscard]] static Mesh optimizedFrom(const spk::Mesh<Vector3> &source);

		template <typename TVertex, typename TExtractor>
			requires std::invocable<TExtractor &, const TVertex &> &&
					 std::convertible_to<std::invoke_result_t<TExtractor &, const TVertex &>, Vector3>
		[[nodiscard]] static Mesh optimizedFrom(const spk::Mesh<TVertex> &source, TExtractor &&extractor)
		{
			return optimizedFrom(from(source, std::forward<TExtractor>(extractor)));
		}
	};
}
