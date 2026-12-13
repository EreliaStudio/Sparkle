#pragma once

#include <array>

#include "engine/rendering/render_command.hpp"
#include "geometry/texture_mesh_3d.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "graphics/opengl/program.hpp"
#include "graphics/opengl/sampler.hpp"

namespace spk
{
	class DrawSkyboxCommand final : public RenderCommand
	{
	public:
		static constexpr std::size_t FaceCount = 6;
		using Sections = std::array<Texture::Section, FaceCount>;

	private:
		MeshBuffer _layout;
		Program _program;
		Sampler _albedo;

		[[nodiscard]] static Program &_sharedProgram();
		[[nodiscard]] static TextureMesh3D _buildMesh(const Sections &sections);

	public:
		DrawSkyboxCommand(Texture::Handle albedo, const Sections &sections);

		void execute(RenderContext &context) const override;
	};
}
