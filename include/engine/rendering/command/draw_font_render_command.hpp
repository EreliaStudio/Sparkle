#pragma once

#include <array>
#include <cstddef>

#include "engine/rendering/render_command.hpp"
#include "geometry/texture_mesh_2d.hpp"
#include "graphics/color.hpp"
#include "graphics/font.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "graphics/opengl/sampler.hpp"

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

		MeshBuffer _layout;
		FontRenderData _data;
		Sampler _sampler;

	public:
		DrawFontRenderCommand(Texture::Handle, TextureMesh2D, Color glyphColor, Color outlineColor, float outlineThickness);
		DrawFontRenderCommand(const Font::Atlas *, TextureMesh2D, Color glyphColor, Color outlineColor, float outlineThickness);
		void execute(RenderContext &) const override;
	};

	static_assert(sizeof(DrawFontRenderCommand::FontRenderData) == 48);
}
