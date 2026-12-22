#pragma once

#include <cstddef>

#include "core/geometry/texture_mesh_2d.hpp"
#include "gpu/opengl/mesh_buffer.hpp"
#include "gpu/opengl/sampler.hpp"
#include "gpu/rendering/render_command.hpp"

namespace spk
{
	class Program;
	class Texture;

	class DrawTextureMeshRenderCommand final : public RenderCommand
	{
	private:
		static Program &_sharedProgram();

		MeshBuffer _layout;
		Sampler _sampler;
		bool _presentSRGB = false;

	public:
		static constexpr std::size_t TextureSamplerBindingPoint = 0;
		DrawTextureMeshRenderCommand(Texture::Handle texture, TextureMesh2D mesh, bool presentSRGB = false);
		DrawTextureMeshRenderCommand(const Texture *texture, TextureMesh2D mesh, bool presentSRGB = false);
		void execute(RenderContext &) const override;
	};
}
