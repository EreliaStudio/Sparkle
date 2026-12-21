#pragma once
#include "simulation/voxel/volume.hpp"
#include "simulation/world/chunk_coordinate.hpp"

namespace spk::Voxel
{
	class Prefab
	{
	public:
		class Builder;
		struct Placement;
		struct Bounds
		{
			World::ChunkWorldCoordinate minimum;
			World::ChunkWorldCoordinate maximum;
		};

	private:
		Volume _volume;
		Vector3Int _anchor;
		Prefab(const Volume &volume, Vector3Int anchor);

	public:
		[[nodiscard]] const Volume &volume() const noexcept
		{
			return _volume;
		}
		[[nodiscard]] const Vector3Int &anchor() const noexcept
		{
			return _anchor;
		}
		[[nodiscard]] Bounds bounds(Shape::HorizontalOrientation orientation) const;
	};

	class Prefab::Builder
	{
		Volume _volume;
		Vector3Int _anchor{};

	public:
		explicit Builder(const Volume &volume) :
			_volume(volume)
		{
		}
		void setAnchor(Vector3Int anchor) noexcept
		{
			_anchor = anchor;
		}
		[[nodiscard]] Prefab build() const
		{
			return Prefab(_volume, _anchor);
		}
	};

	struct Prefab::Placement
	{
		Prefab prefab;
		World::ChunkWorldCoordinate position;
		Shape::HorizontalOrientation orientation = Shape::HorizontalOrientation::XPositive;

		void apply(Volume::Builder &destination, World::ChunkWorldCoordinate origin) const;
	};

}
