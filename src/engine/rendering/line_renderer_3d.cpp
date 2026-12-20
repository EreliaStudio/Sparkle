#include "engine/rendering/line_renderer_3d.hpp"

#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/rendering/render_command.hpp"
#include "engine/transform3d.hpp"
#include "graphics/internal/resource.hpp"
#include "graphics/mesh/vertex_layouts.hpp"
#include "graphics/opengl/program.hpp"
#include "graphics/opengl/state.hpp"
#include "graphics/opengl/uniform.hpp"
#include "spk_gpu_resources.hpp"

namespace spk
{
	namespace
	{
		class LineDrawCommand final : public RenderCommand
		{
		private:
			Mesh3D _mesh;
			MeshBuffer _layout;
			Matrix4x4 _viewProjection;
			RGB _color;

		public:
			LineDrawCommand(Mesh3D mesh, MeshBuffer layout, Matrix4x4 viewProjection, RGB color) :
				_mesh(std::move(mesh)),
				_layout(std::move(layout)),
				_viewProjection(viewProjection),
				_color(color)
			{
			}

			void execute(RenderContext &context) const override
			{
				static Program program(std::string(resources::gpu::text("shaders/shape_cast.vert.glsl")), std::string(resources::gpu::text("shaders/ray.frag.glsl")));
				OpenGL::State::DepthTest{}.apply(context);
				OpenGL::State::Blend::disabled(context).apply(context);
				OpenGL::State::Rasterization{.cullEnabled = false}.apply(context);
				program.activate(context);
				Uniform<Matrix4x4>("uViewProjection", _viewProjection).activate(context);
				Uniform<Vector3>("uColor", {_color.r, _color.g, _color.b}).activate(context);
				_layout.activate(context);
				program.render(Program::Primitive::Lines, IndexBuffer::Type::UnsignedInt, 0, _mesh.indexCount());
			}
		};

	}

	LineRenderer3D::LineRenderer3D(const std::string &name) :
		RenderingComponent3D(name)
	{
	}

	void LineRenderer3D::_append(std::vector<Batch> &batches, Mesh3D mesh, RGB color)
	{
		if (!std::isfinite(color.r) || !std::isfinite(color.g) || !std::isfinite(color.b) || color.r < 0 || color.g < 0 || color.b < 0)
		{
			throw std::invalid_argument("LineRenderer3D requires finite nonnegative color channels");
		}
		if (mesh.indexCount() % 2 != 0)
		{
			throw std::invalid_argument("LineRenderer3D requires pairs of indices");
		}
		if (!mesh.empty())
		{
			MeshBuffer layout(MeshVertexLayout::mesh3D());
			layout.vertexBuffer().bind(mesh.vertexBuffer());
			layout.indexBuffer().bind(mesh.indexBuffer());
			batches.push_back({std::move(mesh), std::move(layout), color});
		}
	}

	void LineRenderer3D::bind(std::vector<Geometry> geometry, bool worldSpace)
	{
		std::vector<Batch> batches;
		for (auto &part : geometry)
		{
			_append(batches, std::move(part.mesh), part.color);
		}
		_batches = std::move(batches);
		_worldSpace = worldSpace;
	}

	void LineRenderer3D::clear() noexcept
	{
		_batches.clear();
	}

	void LineRenderer3D::buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context)
	{
		if (owner() == nullptr || !canContribute() || !context.isLayerMaskCompatible(effectiveLayerMask()))
		{
			return;
		}
		const auto matrix = _worldSpace ? context.viewProjectionMatrix : context.viewProjectionMatrix * owner()->transform().modelMatrix();
		for (const auto &batch : _batches)
		{
			builder.renderPass(EngineView::OpaquePassKey).emplace<LineDrawCommand>(batch.mesh, batch.layout, matrix, batch.color);
		}
	}
}
