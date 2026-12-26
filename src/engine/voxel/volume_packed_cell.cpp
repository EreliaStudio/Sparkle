#include "engine/voxel/packed_cell.hpp"

#include "core/base/exception.hpp"

namespace spk::Voxel
{
	PackedCell::Storage PackedCell::encode(
		std::size_t id,
		Shape::HorizontalOrientation horizontal,
		Shape::VerticalOrientation vertical)
	{
		const auto degrees = static_cast<std::uint32_t>(horizontal);
		if (degrees > 270 || degrees % 90 != 0 ||
			(vertical != Shape::VerticalOrientation::YPositive && vertical != Shape::VerticalOrientation::YNegative))
		{
			throw spk::Exception("Invalid Voxel Volume cell orientation");
		}
		if (id > MaxDefinitionId)
		{
			throw spk::Exception("Voxel Volume Definition ID exceeds 29-bit capacity");
		}
		return (static_cast<Storage>(id) << 3) |
			   (static_cast<Storage>(vertical == Shape::VerticalOrientation::YNegative) << 2) |
			   (degrees / 90);
	}

	PackedCell::Storage PackedCell::definitionId(Storage value) noexcept
	{
		return value >> 3;
	}

	Shape::HorizontalOrientation PackedCell::horizontal(Storage value) noexcept
	{
		return static_cast<Shape::HorizontalOrientation>((value & 3U) * 90);
	}

	Shape::VerticalOrientation PackedCell::vertical(Storage value) noexcept
	{
		return (value & 4U) ? Shape::VerticalOrientation::YNegative : Shape::VerticalOrientation::YPositive;
	}
}
