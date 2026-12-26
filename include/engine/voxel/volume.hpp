#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include "core/container/byte_stream.hpp"
#include "core/math/vector3.hpp"
#include "engine/network/message.hpp"
#include "engine/voxel/definition.hpp"
#include "engine/voxel/packed_cell.hpp"

namespace spk::Voxel
{
	class Volume
	{
	public:
		using PackedCell = spk::Voxel::PackedCell;

		class Builder
		{
		private:
			spk::Vector3UInt _dimensions;
			std::vector<std::uint32_t> _cells;
			std::optional<Definition::Registry> _registry;
			bool _consumed = false;

			void _ensureActive() const;

		public:
			explicit Builder(spk::Vector3UInt dimensions);
			void load(const Volume &volume);
			void load(spk::ByteStream::Reader &reader);
			void bind(const Definition::Registry &registry);
			void set(
				spk::Vector3UInt position,
				std::uint32_t definitionId,
				Shape::HorizontalOrientation horizontal = Shape::HorizontalOrientation::XPositive,
				Shape::VerticalOrientation vertical = Shape::VerticalOrientation::YPositive);
			[[nodiscard]] spk::Vector3UInt dimensions() const noexcept
			{
				return _dimensions;
			}
			[[nodiscard]] PackedCell::Storage atRaw(spk::Vector3UInt position) const;
			[[nodiscard]] std::uint32_t idAt(spk::Vector3UInt position) const;
			void erase(spk::Vector3UInt position);
			void loadPacked(const std::filesystem::path &filename);
			[[nodiscard]] Volume build();
		};

	private:
		struct Data
		{
			spk::Vector3UInt dimensions;
			std::vector<PackedCell::Storage> cells;
		};

		std::shared_ptr<const Data> _data;

		explicit Volume(std::shared_ptr<const Data> data) noexcept;
		friend spk::ByteStream::Writer &operator<<(spk::ByteStream::Writer &writer, const Volume &volume);

	public:
		[[nodiscard]] spk::Vector3UInt dimensions() const noexcept;
		[[nodiscard]] std::uint32_t idAt(spk::Vector3UInt position) const;
		[[nodiscard]] PackedCell::Storage atRaw(spk::Vector3UInt position) const;
	};

	// A self-contained voxel payload, independent of Message headers and transport.
	// Uses a versioned little-endian encoding of dimensions and packed cells.
	spk::ByteStream::Writer &operator<<(spk::ByteStream::Writer &writer, const Volume &volume);
	spk::Message::Writer &operator<<(spk::Message::Writer &writer, const Volume &volume);
	spk::ByteStream::Reader &operator>>(spk::ByteStream::Reader &reader, Volume::Builder &builder);
}
