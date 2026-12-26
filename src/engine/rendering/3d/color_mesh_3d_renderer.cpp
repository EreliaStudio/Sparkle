#include "engine/rendering/3d/color_mesh_3d_renderer.hpp"

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/lighting/system.hpp"
#include "gpu/opengl/vertex_layouts.hpp"
#include "gpu/opengl/program.hpp"
#include "gpu/opengl/state.hpp"
#include "gpu/opengl/uniform.hpp"
#include "gpu/rendering/render_command.hpp"
#include "core/asset/resources.hpp"
#include "engine/ecs3d/transform3d.hpp"
#include "spk_gpu_resources.hpp"

namespace spk
{
	namespace
	{
		class DrawCommand final : public RenderCommand
		{
		private:
			Mesh3D _mesh;
			MeshBuffer _layout;
			Matrix4x4 _model;
			Matrix4x4 _viewProjection;
			RGB _color;
			std::shared_ptr<const Lighting::System> _lighting;

			[[nodiscard]] static Program &_program()
			{
				static Program program = []() {
					Program result(std::string(resources::gpu::text("shaders/color_mesh_3d.vert.glsl")), std::string(resources::gpu::text("shaders/color_mesh_3d.frag.glsl")));
					result.bindShaderStorageBlock("ForwardLighting", Lighting::System::BindingPoint);
					result.bindShaderStorageBlock("ForwardShadows", Lighting::System::ShadowBindingPoint);
					for (std::size_t i = 0; i < Lighting::System::MaxShadowSamplers; ++i)
					{
						result.bindSampler("uShadowMaps[" + std::to_string(i) + "]", 1 + i);
					}
					for (std::size_t i = 0; i < Lighting::System::MaxPointShadowSamplers; ++i)
					{
						result.bindSampler("uPointShadowMaps[" + std::to_string(i) + "]", Lighting::System::PointShadowBindingBase + i);
					}
					return result;
				}();
				return program;
			}

		public:
			DrawCommand(Mesh3D mesh, MeshBuffer layout, Matrix4x4 model, Matrix4x4 viewProjection, RGB color, std::shared_ptr<const Lighting::System> lighting) :
				_mesh(std::move(mesh)),
				_layout(std::move(layout)),
				_model(model),
				_viewProjection(viewProjection),
				_color(color),
				_lighting(std::move(lighting))
			{
			}

			void execute(RenderContext &context) const override
			{
				OpenGL::State::DepthTest{}.apply(context);
				OpenGL::State::Blend::disabled(context).apply(context);
				OpenGL::State::Rasterization{.cullEnabled = false}.apply(context);
				auto &program = _program();
				program.activate(context);
				Uniform<Matrix4x4>("uModel", _model).activate(context);
				Uniform<Matrix4x4>("uViewProjection", _viewProjection).activate(context);
				Uniform<Vector3>("uColor", {_color.r, _color.g, _color.b}).activate(context);
				_lighting->activate(context);
				const auto shadows = _lighting->activateShadows(context);
				_layout.activate(context);
				program.render(Program::Primitive::Triangles, IndexBuffer::Type::UnsignedInt, 0, _mesh.indexCount());
			}
		};
	}

	ColorMesh3DGraphics::ColorMesh3DGraphics() :
		_layout(MeshVertexLayout::mesh3D())
	{
	}

	void ColorMesh3DGraphics::bind(Mesh3D mesh)
	{
		MeshBuffer layout(MeshVertexLayout::mesh3D());
		if (!mesh.empty())
		{
			layout.vertexBuffer().bind(mesh.vertexBuffer());
			layout.indexBuffer().bind(mesh.indexBuffer());
		}
		_mesh = std::move(mesh);
		_layout = std::move(layout);
	}

	const Mesh3D &ColorMesh3DGraphics::mesh() const noexcept
	{
		return _mesh;
	}

	void ColorMesh3DGraphics::setColor(RGB color)
	{
		if (!std::isfinite(color.r) || !std::isfinite(color.g) || !std::isfinite(color.b) || color.r < 0 || color.g < 0 || color.b < 0)
		{
			throw std::invalid_argument("ColorMesh3DRenderer requires finite nonnegative color channels");
		}
		_color = color;
	}

	const RGB &ColorMesh3DGraphics::color() const noexcept
	{
		return _color;
	}

	void ColorMesh3DGraphics::buildRenderSnapshot(RenderSnapshot::Builder &builder, const Matrix4x4 &model, const EngineView::CaptureContext &context) const
	{
		if (_mesh.empty())
		{
			return;
		}
		const Light::Selection emptySelection;
		const auto &selection = context.lightSelection ? *context.lightSelection : emptySelection;
		const auto lighting = std::make_shared<const Lighting::System>(selection, context.ambientRGB, context.lightChannel, context.captureOrdinal, context.shadowResultCollection);
		builder.renderPass(EngineView::OpaquePassKey).emplace<DrawCommand>(_mesh, _layout, model, context.viewProjectionMatrix, _color, lighting);
	}

	ColorMesh3DRenderer::ColorMesh3DRenderer(const std::string &name) :
		RenderingComponent3D(name)
	{
	}

	void ColorMesh3DRenderer::bind(Mesh3D mesh)
	{
		_graphics.bind(std::move(mesh));
	}

	const Mesh3D &ColorMesh3DRenderer::mesh() const noexcept
	{
		return _graphics.mesh();
	}

	void ColorMesh3DRenderer::setColor(RGB color)
	{
		_graphics.setColor(color);
	}

	const RGB &ColorMesh3DRenderer::color() const noexcept
	{
		return _graphics.color();
	}

	void ColorMesh3DRenderer::buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context)
	{
		if (owner() == nullptr || !canContribute() || !context.isLayerMaskCompatible(effectiveLayerMask()))
		{
			return;
		}
		_graphics.buildRenderSnapshot(builder, owner()->transform().modelMatrix(), context);
	}
}
