#pragma once

#include <chrono>
#include <string>
#include <variant>

#include "design_pattern/contract_provider.hpp"
#include "graphics/opengl/texture.hpp"
#include "type/orientation.hpp"
#include "ui/widget/panel.hpp"

namespace spk
{
	class ToggleSwitch : public Widget
	{
	public:
		using Duration = std::chrono::steady_clock::duration;
		using StateProvider = ContractProvider<bool>;
		using StateCallback = StateProvider::callback_type;
		using StateContract = StateProvider::Contract;

	private:
		bool _checked = false;
		bool _animating = false;
		bool _pressed = false;
		float _visualRatio = 0.0f;
		float _animationStart = 0.0f;
		Duration _animationElapsed{};
		Duration _animationDuration = std::chrono::milliseconds(150);
		Orientation _orientation = Orientation::Horizontal;
		Vector2UInt _padding{2, 2};
		struct ImageBackground
		{
			const Texture *texture = nullptr;
			Texture::Section section = Texture::Section::whole;
		};
		using Background = std::variant<ImageBackground, const SpriteSheet *>;
		Background _uncheckedBackground{ImageBackground{}};
		Background _checkedBackground{ImageBackground{}};
		Panel _outline;
		Panel _thumb;
		StateProvider _stateProvider;

		[[nodiscard]] static const Texture *_texture(const Background &background) noexcept;
		[[nodiscard]] static const Texture::Section &_section(const Background &background) noexcept;
		void _cancelPress() noexcept;
		void _updateVisualGeometry();
		void _updateSizeHint() override;
		void _updateState(UpdateContext &context) override;
		void _buildRenderSnapshot(RenderSnapshot::Builder &builder) override;
		void _onGeometryChange() override;
		void _onFocusReleased(FocusMode::Channel channel) noexcept override;
		void _onDeactivation() noexcept override;
		void _onWindowFocusLostEvent(WindowFocusLostEvent &event) override;
		void _onMouseButtonPressedEvent(MouseButtonPressedEvent &event) override;
		void _onMouseButtonReleasedEvent(MouseButtonReleasedEvent &event) override;

	public:
		explicit ToggleSwitch(std::string name, Widget *parent = nullptr);
		void applyStyle(const Style &style) override;

		void setChecked(bool checked);
		void toggle();
		void setOrientation(Orientation orientation);
		void setPadding(const Vector2UInt &padding);
		void setAnimationDuration(Duration duration);
		void setUncheckedBackgroundTexture(const Texture *texture, const Texture::Section &section = Texture::Section::whole);
		void setUncheckedBackgroundTexture(const SpriteSheet *texture);
		void setCheckedBackgroundTexture(const Texture *texture, const Texture::Section &section = Texture::Section::whole);
		void setCheckedBackgroundTexture(const SpriteSheet *texture);
		void setOutlineTexture(const SpriteSheet *texture);
		void setOutlineCornerSize(const Vector2Int &cornerSize);
		void setThumbTexture(const SpriteSheet *texture);
		void setThumbCornerSize(const Vector2Int &cornerSize);

		[[nodiscard]] bool isChecked() const noexcept;
		[[nodiscard]] bool isAnimating() const noexcept;
		[[nodiscard]] float visualRatio() const noexcept;
		[[nodiscard]] Orientation orientation() const noexcept;
		[[nodiscard]] const Vector2UInt &padding() const noexcept;
		[[nodiscard]] Duration animationDuration() const noexcept;
		[[nodiscard]] const Texture *uncheckedBackgroundTexture() const noexcept;
		[[nodiscard]] const Texture::Section &uncheckedBackgroundSection() const noexcept;
		[[nodiscard]] const Texture *checkedBackgroundTexture() const noexcept;
		[[nodiscard]] const Texture::Section &checkedBackgroundSection() const noexcept;
		[[nodiscard]] const SpriteSheet *outlineTexture() const noexcept;
		[[nodiscard]] const Vector2Int &outlineCornerSize() const noexcept;
		[[nodiscard]] const SpriteSheet *thumbTexture() const noexcept;
		[[nodiscard]] const Vector2Int &thumbCornerSize() const noexcept;
		[[nodiscard]] StateContract subscribeToState(StateCallback callback);
	};
}
