#pragma once

#include <cstdint>

#include "simulation/voxel/cell.hpp"
#include "simulation/voxel/geometry.hpp"
#include "simulation/voxel/occlusion/cache.hpp"
#include "simulation/voxel/volume.hpp"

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
