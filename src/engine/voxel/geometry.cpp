#include "engine/voxel/geometry.hpp"

#include <limits>
#include <utility>

#include "core/base/exception.hpp"

namespace spk::Voxel
{
	Geometry::Geometry() :
		_data(std::make_shared<const Data>())
	{
	}

	Geometry::Geometry(
		Geometry::SurfaceMesh opaque,
		Geometry::SurfaceMesh translucent,
		spk::Geometry::Mesh depth,
		std::vector<Definition::Slot> slots)
	{
		MaterialIndices indices;
		for (std::size_t index = 0; index < slots.size(); ++index)
		{
			if (index > std::numeric_limits<std::uint32_t>::max() ||
				!indices.emplace(slots[index].name, static_cast<std::uint32_t>(index)).second)
			{
				throw spk::Exception("Voxel Geometry: duplicate or invalid material index");
			}
		}
		_data = std::make_shared<const Data>(
			Data{std::move(opaque), std::move(translucent), std::move(depth), std::move(slots), std::move(indices)});
	}

	const Geometry::SurfaceMesh &Geometry::opaqueMesh() const noexcept
	{
		return _data->opaque;
	}

	const Geometry::SurfaceMesh &Geometry::transparentMesh() const noexcept
	{
		return _data->translucent;
	}

	const spk::Geometry::Mesh &Geometry::depthMesh() const noexcept
	{
		return _data->depth;
	}

	const std::vector<Definition::Slot> &Geometry::materialSlots() const noexcept
	{
		return _data->slots;
	}

	const Geometry::MaterialIndices &Geometry::materialIndices() const noexcept
	{
		return _data->materialIndices;
	}

	const Definition::Slot &Geometry::materialSlot(std::uint32_t index) const
	{
		if (index >= materialSlots().size())
		{
			throw spk::Exception("Voxel Geometry: material index out of range");
		}
		return materialSlots()[index];
	}
}
