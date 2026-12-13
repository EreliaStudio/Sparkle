#pragma once

#include "engine/rendering/command/viewport_uniform_render_command.hpp"
#include "engine/rendering/render_command.hpp"
#include "geometry/texture_mesh_2d.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "graphics/opengl/sampler.hpp"
#include "math/vector2.hpp"

namespace spk
{
	class Program;

	class EngineViewCompositionCommand final : public RenderCommand
	{
	private:
		static Program &_sharedProgram();
		static TextureMesh2D _quad(Vector2UInt resolution);

		MeshBuffer _layout;
		Sampler _opaque;
		Sampler _accumulation;
		Sampler _revealage;
		ViewportUniformRenderCommand _viewport;
		float _exposure;

	public:
		EngineViewCompositionCommand(
			Texture::Handle opaque,
			Texture::Handle accumulation,
			Texture::Handle revealage,
			Vector2UInt resolution,
			float exposure);
		void execute(RenderContext &context) const override;
	};
}
