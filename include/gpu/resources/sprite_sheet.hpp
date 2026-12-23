#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "core/asset/factory.hpp"
#include "gpu/resources/image.hpp"

namespace spk
{
	class SpriteSheet final : public Image
	{
	public:
		using Sprite = Texture::Section;

	private:
		Vector2UInt _nbSprite{0, 0};
		void _setSpriteCount(const Vector2UInt &spriteCount);

	public:
		using Texture::resolution;
		[[nodiscard]] Texture resolution(const Vector2UInt &available) const override;

		SpriteSheet();
		SpriteSheet(std::span<const std::uint8_t> data, const Vector2UInt &spriteCount);
		[[nodiscard]] std::unique_ptr<GPUResource> clone() const override
		{
			auto result = std::make_unique<SpriteSheet>(*this);
			result->_setState(_cloneState());
			result->_cloneResolutions(handle());
			return result;
		}

		[[nodiscard]] static SpriteSheet open(const std::filesystem::path &path, const Vector2UInt &spriteCount);

		[[nodiscard]] const Vector2UInt &nbSprite() const noexcept;
		[[nodiscard]] Vector2 unit() const noexcept;
		[[nodiscard]] std::size_t spriteCount() const noexcept;
		[[nodiscard]] std::vector<Sprite> sprites() const;

		[[nodiscard]] std::size_t spriteID(const Vector2UInt &coord) const;
		[[nodiscard]] Sprite sprite(const Vector2UInt &coord) const;
		[[nodiscard]] Sprite sprite(std::size_t spriteID) const;
	};
}

namespace spk::Asset
{
	template <>
	struct Factory<spk::SpriteSheet>
	{
		[[nodiscard]] static spk::SpriteSheet create(Manager &assets, const std::string &id, const JSON::Value &config);
	};
}
