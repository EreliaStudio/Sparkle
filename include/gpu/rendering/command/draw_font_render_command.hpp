#pragma once

#include <array>
#include <cstddef>

#include "core/geometry/texture_mesh_2d.hpp"
#include "gpu/resources/font.hpp"
#include "gpu/opengl/mesh_buffer.hpp"
#include "gpu/opengl/sampler.hpp"
#include "gpu/rendering/render_command.hpp"
#include "core/base/color.hpp"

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
