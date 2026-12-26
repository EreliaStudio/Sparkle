#pragma once

#include <cstddef>

#include "core/geometry/texture_mesh_2d.hpp"
#include "gpu/opengl/mesh_buffer.hpp"
#include "gpu/opengl/sampler.hpp"
#include "gpu/rendering/render_command.hpp"
#include "gpu/resources/sprite_sheet.hpp"
#include "core/math/rect2d.hpp"
#include "core/math/vector4.hpp"

namespace spk
{
	class Program;
	class UniformBuffer;

	class NineSliceRenderCommand final : public RenderCommand
	{
	public:
		static constexpr std::size_t TextureSamplerBindingPoint = 0;
		static constexpr std::size_t RenderDataUBOBindingPoint = 1;

	private:
		struct RenderData
		{
			Vector4Int geometry;
			Vector4UInt corner;
		};
		static_assert(sizeof(RenderData) == 32);

		static const SpriteSheet &_sheet(const SpriteSheet *);
		static TextureMesh2D _mesh(Rect2D, Vector2UInt, float);
		static Program &_sharedProgram();

		MeshBuffer _layout;
		RenderData _data;
		Sampler _sampler;

	public:
		NineSliceRenderCommand(const SpriteSheet *, Rect2D, Vector2UInt cornerSize, float depth = 0);
		void execute(RenderContext &) const override;
	};
}
