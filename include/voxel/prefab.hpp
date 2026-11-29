#pragma once
#include "voxel/volume.hpp"
#include "world/chunk_coordinate.hpp"
#include <unordered_map>

namespace spk::Voxel
{
	class Prefab
	{
	public:
		class Builder;
		class Registry;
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

	class Prefab::Registry
	{
	public:
		using ID = std::string;
		class Builder;

	private:
		using PrefabCollection = std::unordered_map<ID, Prefab>;
		std::shared_ptr<const PrefabCollection> _collection;
		explicit Registry(const PrefabCollection &collection);

	public:
		Registry();
		[[nodiscard]] const Prefab &at(const ID &id) const;
		[[nodiscard]] const Prefab &operator[](const ID &id) const
		{
			return at(id);
		}
		[[nodiscard]] const Prefab *tryGet(const ID &id) const;
		[[nodiscard]] bool contains(const ID &id) const
		{
			return _collection->contains(id);
		}
		[[nodiscard]] std::size_t size() const noexcept
		{
			return _collection->size();
		}
	};

	class Prefab::Registry::Builder
	{
		PrefabCollection _collection;

	public:
		void add(const ID &id, const Prefab &prefab);
		[[nodiscard]] Registry build() const
		{
			return Registry(_collection);
		}
	};
}
