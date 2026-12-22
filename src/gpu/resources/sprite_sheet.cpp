#include "gpu/resources/sprite_sheet.hpp"

#include <stdexcept>

namespace spk
{
	Texture SpriteSheet::resolution(const Vector2UInt &available) const
	{
		return Texture::resolution([&](const Texture &candidate) {
			return _nbSprite.x != 0 && _nbSprite.y != 0 &&
				   candidate.size().x % _nbSprite.x == 0 && candidate.size().y % _nbSprite.y == 0 &&
				   candidate.size().x / _nbSprite.x <= available.x && candidate.size().y / _nbSprite.y <= available.y;
		});
	}

	SpriteSheet::SpriteSheet() :
		Image()
	{
	}

	SpriteSheet::SpriteSheet(std::span<const std::uint8_t> data, const Vector2UInt &spriteCount) :
		Image(data)
	{
		_setSpriteCount(spriteCount);
	}

	void SpriteSheet::_setSpriteCount(const Vector2UInt &spriteCount)
	{
		if (spriteCount.x == 0 || spriteCount.y == 0)
		{
			throw std::invalid_argument("SpriteSheet: sprite count cannot be zero");
		}

		_nbSprite = spriteCount;
	}

	SpriteSheet SpriteSheet::open(const std::filesystem::path &path, const Vector2UInt &spriteCount)
	{
		SpriteSheet result;
		result._loadFromFile(path);
		result._setSpriteCount(spriteCount);
		return result;
	}

	const Vector2UInt &SpriteSheet::nbSprite() const noexcept
	{
		return _nbSprite;
	}

	Vector2 SpriteSheet::unit() const noexcept
	{
		if (spriteCount() == 0)
		{
			return {0.0f, 0.0f};
		}
		return Vector2(1.0f, 1.0f) / Vector2(static_cast<float>(_nbSprite.x), static_cast<float>(_nbSprite.y));
	}

	std::size_t SpriteSheet::spriteCount() const noexcept
	{
		return static_cast<std::size_t>(_nbSprite.x) * static_cast<std::size_t>(_nbSprite.y);
	}

	std::vector<SpriteSheet::Sprite> SpriteSheet::sprites() const
	{
		std::vector<Sprite> result;
		result.reserve(spriteCount());
		for (std::size_t id = 0; id < spriteCount(); ++id)
		{
			result.push_back(sprite(id));
		}
		return result;
	}

	std::size_t SpriteSheet::spriteID(const Vector2UInt &coord) const
	{
		if (coord.x >= _nbSprite.x || coord.y >= _nbSprite.y)
		{
			throw std::out_of_range("SpriteSheet: sprite coordinates out of range");
		}

		return static_cast<std::size_t>(_nbSprite.x) * static_cast<std::size_t>(coord.y) + static_cast<std::size_t>(coord.x);
	}

	SpriteSheet::Sprite SpriteSheet::sprite(const Vector2UInt &coord) const
	{
		return sprite(spriteID(coord));
	}

	SpriteSheet::Sprite SpriteSheet::sprite(std::size_t spriteID) const
	{
		if (spriteID >= spriteCount())
		{
			throw std::out_of_range("SpriteSheet: sprite ID out of range");
		}

		const Vector2 size = unit();
		const Vector2 anchor(static_cast<float>(spriteID % _nbSprite.x) * size.x, static_cast<float>(spriteID / _nbSprite.x) * size.y);
		return {anchor, size};
	}
}
