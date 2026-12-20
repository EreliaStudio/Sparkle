#include "ui/widget.hpp"

#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string_view>
#include <utility>

#include "graphics/font.hpp"
#include "graphics/image.hpp"
#include "graphics/internal/resource.hpp"
#include "graphics/sprite_sheet.hpp"
#include "spk_widget_resources.hpp"

namespace spk
{
	Widget::Style::Style() = default;
	Widget::Style::~Style() = default;
	Widget::Style::Style(Style &&) noexcept = default;
	Widget::Style &Widget::Style::operator=(Style &&) noexcept = default;

	CachedData<Widget::Style> Widget::defaultStyle([] {
		const auto bytes = [](std::string_view path) {
			const resources::Data data = resources::widget::get(path);
			return std::span<const std::uint8_t>{reinterpret_cast<const std::uint8_t *>(data.data()), data.size()};
		};
		const auto font = [](std::string_view path) {
			const resources::Data data = resources::widget::get(path);
			Font::Data fontData(data.size());
			std::memcpy(fontData.data(), data.data(), data.size());
			return std::make_unique<Font>(Font::fromRawData(std::move(fontData)));
		};

		Style style;
		style.font = font("fonts/liberation_sans_regular.ttf");
		style.iconsetImage = std::make_unique<Image>(bytes("textures/default_iconset.png"));
		style.iconset = std::make_unique<SpriteSheet>(bytes("textures/default_iconset.png"), Vector2UInt{10, 10});
		for (const auto path : {"textures/default_iconset_16.png", "textures/default_iconset_8.png"})
		{
			style.iconset->addResolution(bytes(path));
			style.iconsetImage->addResolution(bytes(path));
		}
		style.nineSlice = std::make_unique<SpriteSheet>(bytes("textures/default_nine_slice.png"), Vector2UInt{3, 3});
		style.darkNineSlice = std::make_unique<SpriteSheet>(bytes("textures/default_nine_slice_dark.png"), Vector2UInt{3, 3});
		style.darkerNineSlice = std::make_unique<SpriteSheet>(bytes("textures/default_nine_slice_darker.png"), Vector2UInt{3, 3});
		style.lightNineSlice = std::make_unique<SpriteSheet>(bytes("textures/default_nine_slice_light.png"), Vector2UInt{3, 3});
		style.sliderBody = std::make_unique<SpriteSheet>(bytes("textures/default_slider_body.png"), Vector2UInt{3, 3});
		style.menuBreak = std::make_unique<SpriteSheet>(bytes("textures/default_break.png"), Vector2UInt{3, 1});
		style.toggleSwitchOutline = std::make_unique<SpriteSheet>(bytes("textures/default_toggle_switch_nine_slice.png"), Vector2UInt{3, 3});
		style.toggleSwitchThumb = std::make_unique<SpriteSheet>(bytes("textures/default_toggle_switch_thumb_nine_slice.png"), Vector2UInt{3, 3});
		style.toggleSwitchOffBackground = std::make_unique<SpriteSheet>(bytes("textures/default_toggle_switch_off_background.png"), Vector2UInt{3, 3});
		style.toggleSwitchOnBackground = std::make_unique<SpriteSheet>(bytes("textures/default_toggle_switch_on_background.png"), Vector2UInt{3, 3});
		return style;
	});
}
