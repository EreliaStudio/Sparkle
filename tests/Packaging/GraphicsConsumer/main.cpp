#include <sparkle.hpp>
#include <spk_resources_gpu.hpp>
#include <spk_resources_ui_style.hpp>

#include <chrono>
#include <string_view>

namespace
{
	class DeviceSystem final : public spk::RenderingSystem
	{
	public:
		int updates = 0;

	protected:
		void _updateState(
			spk::UpdateContext &,
			spk::DeviceContext &) override
		{
			++updates;
		}
	};
}

int main()
{
	constexpr std::string_view iconPath = "textures/default_iconset.png";
	if (!spk::resources::ui::style::contains(iconPath) ||
		spk::resources::ui::style::get(iconPath).empty() ||
		!spk::resources::ui::style::find(iconPath).has_value() ||
		spk::resources::ui::style::find("textures/missing.png").has_value() ||
		spk::resources::ui::style::text("examples/hello.txt").empty() ||
		!spk::resources::gpu::contains("shaders/draw_color_mesh.vert.glsl") ||
		spk::resources::gpu::text("shaders/draw_color_mesh.vert.glsl").empty())
	{
		return 1;
	}

	spk::Engine engine;
	auto &system = engine.addSystem<DeviceSystem>();
	spk::UpdateContext updateContext{
		.time = std::chrono::steady_clock::duration{},
		.deltaTime = std::chrono::milliseconds(16)};
	spk::Keyboard keyboard;
	spk::Mouse mouse;
	spk::Controller controller;
	spk::DeviceContext deviceContext{keyboard, mouse, controller};

	engine.updateState(updateContext, deviceContext);
	return system.updates == 1 ? 0 : 1;
}
