#pragma once

#include <cstdint>

#include "engine/voxel/cell.hpp"
#include "engine/voxel/geometry.hpp"
#include "engine/voxel/occlusion/cache.hpp"
#include "engine/voxel/volume.hpp"

namespace spk::Voxel
{
	class Mesher
	{
	private:
		Occlusion::Cache *_cache = nullptr;
		float _tolerance = 1.0e-5f;

	protected:
		struct OutsideCell
		{
			enum class State
			{
				Empty,
				Occupied,
				Unknown
			};

			State state = State::Empty;
			Cell cell{};
		};

		[[nodiscard]] virtual OutsideCell outsideCell(
			spk::Vector3UInt position,
			Shape::Face direction,
			const Definition::Registry &registry) const;

	public:
		virtual ~Mesher() = default;

		void attachCache(Occlusion::Cache &cache) noexcept;
		void detachCache() noexcept;
		void setTolerance(float tolerance);
		[[nodiscard]] float tolerance() const noexcept;
		[[nodiscard]] Geometry bake(const Volume &volume, const Definition::Registry &registry) const;
	};
}
