#pragma once

#include <memory>

#include <array>
#include <cstddef>

#include "geometry/texture_mesh_2d.hpp"
#include "graphics/opengl/layout_buffer.hpp"
#include "graphics/color.hpp"
#include "graphics/font.hpp"
#include "graphics/opengl/sampler.hpp"
#include "rendering/render_command.hpp"

namespace spk
{
	class Program;
	class UniformBuffer;

	class DrawFontRenderCommand final : public RenderCommand
	{
	public:
		static constexpr std::size_t AtlasSamplerBindingPoint = 0;
		static constexpr std::size_t FontDataUBOBindingPoint = 1;

		struct FontRenderData
		{
			Color glyphColor;
			Color outlineColor;
			float outlineThickness;
			std::array<float, 3> padding{};
		};

	private:
		static Program &_sharedProgram();

		std::shared_ptr<LayoutBuffer> _layout;
		FontRenderData _data;
		Sampler _sampler;

	public:
		DrawFontRenderCommand(Texture::Handle, TextureMesh2D, Color glyphColor, Color outlineColor, float outlineThickness);
		DrawFontRenderCommand(const Font::Atlas *, TextureMesh2D, Color glyphColor, Color outlineColor, float outlineThickness);
		void execute(RenderContext &) const override;
	};

	static_assert(sizeof(DrawFontRenderCommand::FontRenderData) == 48);
}
