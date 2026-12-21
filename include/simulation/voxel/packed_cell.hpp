#pragma once
#include "simulation/voxel/shape.hpp"
namespace spk::Voxel
{
	struct PackedCell
	{
		using Storage = std::uint32_t;
		static constexpr Storage Air = 0;
		static constexpr Storage MaxDefinitionId = (Storage{1} << 29) - 1;

		[[nodiscard]] static Storage encode(
			std::size_t id,
			Shape::HorizontalOrientation horizontal,
			Shape::VerticalOrientation vertical);
		[[nodiscard]] static Storage definitionId(Storage value) noexcept;
		[[nodiscard]] static Shape::HorizontalOrientation horizontal(Storage value) noexcept;
		[[nodiscard]] static Shape::VerticalOrientation vertical(Storage value) noexcept;
	};

}
