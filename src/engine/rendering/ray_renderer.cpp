#include "engine/rendering/ray_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/rendering/render_command.hpp"
#include "geometry/mesh_3d.hpp"
#include "graphics/internal/resource.hpp"
#include "graphics/mesh/vertex_layouts.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "graphics/opengl/program.hpp"
#include "graphics/opengl/state.hpp"
#include "graphics/opengl/uniform.hpp"
#include "spk_gpu_resources.hpp"

namespace spk
{
	namespace
	{
		class RayDrawCommand final : public RenderCommand
		{
		private:
			Vector3 _start;
			Vector3 _end;
			Matrix4x4 _viewProjection;
			RGB _color;

			[[nodiscard]] static const MeshBuffer &_layout()
			{
				static const MeshBuffer layout = [] {
					Mesh3D::Builder builder;
					const auto first = builder.addVertex({{0, 0, 0}, {}});
					const auto last = builder.addVertex({{1, 0, 0}, {}});
					builder.addIndex(first);
					builder.addIndex(last);
					const auto mesh = std::move(builder).build();
					MeshBuffer result(MeshVertexLayout::mesh3D());
					result.vertexBuffer().bind(mesh.vertexBuffer());
					result.indexBuffer().bind(mesh.indexBuffer());
					return result;
				}();
				return layout;
			}

		public:
			RayDrawCommand(Vector3 start, Vector3 end, Matrix4x4 viewProjection, RGB color) :
				_start(start),
				_end(end),
				_viewProjection(viewProjection),
				_color(color)
			{
			}

			void execute(RenderContext &context) const override
			{
				static Program program(std::string(resources::gpu::text("shaders/ray.vert.glsl")), std::string(resources::gpu::text("shaders/ray.frag.glsl")));
				OpenGL::State::DepthTest{}.apply(context);
				OpenGL::State::Blend::disabled(context).apply(context);
				OpenGL::State::Rasterization{.cullEnabled = false}.apply(context);
				program.activate(context);
				Uniform<Matrix4x4>("uViewProjection", _viewProjection).activate(context);
				Uniform<Vector3>("uStart", _start).activate(context);
				Uniform<Vector3>("uEnd", _end).activate(context);
				Uniform<Vector3>("uColor", {_color.r, _color.g, _color.b}).activate(context);
				_layout().activate(context);
				program.render(Program::Primitive::Lines, IndexBuffer::Type::UnsignedInt, 0, 2);
			}
		};
	}

	RayRenderer::RayRenderer(const std::string &name) :
		RenderingComponent3D(name)
	{
	}

	void RayRenderer::bind(const Geometry::Ray &ray)
	{
		bind(ray, ray.length());
	}

	void RayRenderer::bind(const Geometry::Ray &ray, double maximumDisplayDistance)
	{
		if (!std::isfinite(maximumDisplayDistance) || maximumDisplayDistance < 0)
		{
			throw std::invalid_argument("RayRenderer requires a finite nonnegative display distance");
		}
		const double distance = (std::min)(ray.length(), maximumDisplayDistance);
		const auto end = TVector3<double>(ray.origin()) + ray.direction() * TVector3<double>{distance, distance, distance};
		const double limit = (std::numeric_limits<float>::max)();
		for (const double coordinate : end.data)
		{
			if (!std::isfinite(coordinate) || std::abs(coordinate) > limit)
			{
				throw std::invalid_argument("RayRenderer endpoint cannot be represented in world coordinates");
			}
		}
		_segment = Segment{ray.origin(), Vector3(end)};
	}

	void RayRenderer::clear() noexcept
	{
		_segment.reset();
	}

	void RayRenderer::setColor(RGB color)
	{
		if (!std::isfinite(color.r) || !std::isfinite(color.g) || !std::isfinite(color.b) || color.r < 0 || color.g < 0 || color.b < 0)
		{
			throw std::invalid_argument("RayRenderer requires finite nonnegative color channels");
		}
		_color = color;
	}

	const RGB &RayRenderer::color() const noexcept
	{
		return _color;
	}

	void RayRenderer::buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context)
	{
		if (owner() == nullptr || !_segment || _segment->start == _segment->end || !canContribute() || !context.isLayerMaskCompatible(effectiveLayerMask()))
		{
			return;
		}
		builder.renderPass(EngineView::OpaquePassKey).emplace<RayDrawCommand>(_segment->start, _segment->end, context.viewProjectionMatrix, _color);
	}
}
