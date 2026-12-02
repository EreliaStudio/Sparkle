#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include "geometry/geometric_mesh.hpp"

namespace spk::Geometry
{
	class MeshOptimizer
	{
	public:
		[[nodiscard]] static Mesh optimize(const spk::Mesh<Vector3> &source);

		template <typename TVertex, typename TExtractor>
			requires std::invocable<TExtractor, const TVertex &> &&
					 std::convertible_to<std::invoke_result_t<TExtractor, const TVertex &>, Vector3>
		[[nodiscard]] static Mesh optimize(const spk::Mesh<TVertex> &source, TExtractor &&extractor)
		{
			return optimize(Mesh::from(source, std::forward<TExtractor>(extractor)));
		}
	};
}
