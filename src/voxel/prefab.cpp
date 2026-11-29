#include "voxel/prefab.hpp"
#include <algorithm>
#include <limits>

namespace
{
	using Position = spk::World::ChunkWorldCoordinate;
	using Orientation = spk::Voxel::Shape::HorizontalOrientation;
	Position rotate(Position v, Orientation angle)
	{
		switch (angle)
		{
		case Orientation::XPositive:
			return v;
		case Orientation::ZNegative:
			return {v.z, v.y, -v.x};
		case Orientation::XNegative:
			return {-v.x, v.y, -v.z};
		case Orientation::ZPositive:
			return {-v.z, v.y, v.x};
		}
		throw spk::Exception("Invalid prefab orientation");
	}

	std::int64_t checkedAdd(std::int64_t a, std::int64_t b)
	{
		using Limits = std::numeric_limits<std::int64_t>;
		if ((b > 0 && a > Limits::max() - b) || (b < 0 && a < Limits::min() - b))
		{
			throw spk::Exception("Prefab extends beyond the world coordinate range");
		}
		return a + b;
	}
}

namespace spk::Voxel
{
	Prefab::Prefab(const Volume &volume, Vector3Int anchor) :
		_volume(volume),
		_anchor(anchor)
	{
	}

	Prefab::Bounds Prefab::bounds(Orientation orientation) const
	{
		const Position first = Position{} - Position(_anchor);
		const Position last = first + Position(_volume.dimensions()) - Position{1, 1, 1};
		const auto a = rotate(first, orientation);
		const auto b = rotate(last, orientation);
		return {{std::min(a.x, b.x), a.y, std::min(a.z, b.z)}, {std::max(a.x, b.x), b.y, std::max(a.z, b.z)}};
	}

	void Prefab::Placement::apply(Volume::Builder &destination, Position origin) const
	{
		const auto extent = prefab.bounds(orientation);
		const Position dimensions(destination.dimensions());
		Position first, last;
		for (std::size_t axis = 0; axis < 3; ++axis)
		{
			const auto low = checkedAdd(position.data[axis], extent.minimum.data[axis]);
			const auto high = checkedAdd(position.data[axis], extent.maximum.data[axis]);
			const auto end = checkedAdd(origin.data[axis], dimensions.data[axis] - 1);
			if (high < origin.data[axis] || low > end)
			{
				return;
			}
			first.data[axis] = std::max(low, origin.data[axis]) - origin.data[axis];
			last.data[axis] = std::min(high, end) - origin.data[axis];
		}
		const auto yaw = static_cast<unsigned>(orientation);
		const auto inverse = static_cast<Orientation>((360 - yaw) % 360);
		for (auto z = first.z; z <= last.z; ++z)
		{
			for (auto y = first.y; y <= last.y; ++y)
			{
				for (auto x = first.x; x <= last.x; ++x)
				{
					const Position local{x, y, z};
					const auto source = rotate((origin + local) - position, inverse) + Position(prefab.anchor());
					const auto packed = prefab.volume().atRaw(Vector3UInt(source));
					const auto id = PackedCell::definitionId(packed);
					const Vector3UInt target(local);
					if (id != 0 && id > destination.idAt(target))
					{
						const auto horizontal = (static_cast<unsigned>(PackedCell::horizontal(packed)) + yaw) % 360;
						destination.set(target, id, static_cast<Orientation>(horizontal), PackedCell::vertical(packed));
					}
				}
			}
		}
	}

	Prefab::Registry::Registry() :
		Registry(PrefabCollection{})
	{
	}
	Prefab::Registry::Registry(const PrefabCollection &collection) :
		_collection(std::make_shared<const PrefabCollection>(collection))
	{
	}
	const Prefab *Prefab::Registry::tryGet(const ID &id) const
	{
		const auto found = _collection->find(id);
		return found == _collection->end() ? nullptr : &found->second;
	}
	const Prefab &Prefab::Registry::at(const ID &id) const
	{
		if (const auto *value = tryGet(id))
		{
			return *value;
		}
		throw Exception("Unknown prefab: " + id);
	}
	void Prefab::Registry::Builder::add(const ID &id, const Prefab &prefab)
	{
		if (id.empty() || !_collection.try_emplace(id, prefab).second)
		{
			throw Exception("Empty or duplicate prefab identifier: " + id);
		}
	}
}
