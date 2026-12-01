#include "primitive3d/renderer.hpp"

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/transform3d.hpp"
#include "graphics/internal/resource.hpp"
#include "graphics/mesh/vertex_layouts.hpp"
#include "graphics/opengl/program.hpp"
#include "graphics/opengl/state.hpp"
#include "graphics/opengl/uniform.hpp"
#include "lighting/system.hpp"
#include "primitive3d/mesh.hpp"
#include "rendering/render_command.hpp"

namespace spk::Primitive3D
{
	namespace
	{
		class DrawCommand final : public RenderCommand
		{
		private:
			TextureMesh3D _mesh;
			MeshBuffer _layout;
			Matrix4x4 _model;
			Matrix4x4 _viewProjection;
			RGB _color;
			std::shared_ptr<const Lighting::System> _lighting;

			[[nodiscard]] static Program &_program()
			{
				static Program program = []() {
					std::string fragment(resources::text("shaders/voxel_opaque.frag.glsl"));
					const auto versionEnd = fragment.find('\n');
					if (versionEnd == std::string::npos)
					{
						throw std::runtime_error("Missing shader version");
					}
					fragment.insert(versionEnd + 1, "#define SPK_PRIMITIVE_SOLID 1\n");
					Program result(std::string(resources::text("shaders/primitive_3d.vert.glsl")), std::move(fragment));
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
			DrawCommand(TextureMesh3D mesh, MeshBuffer layout, Matrix4x4 model, Matrix4x4 viewProjection, RGB color, std::shared_ptr<const Lighting::System> lighting) :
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

	Renderer::Renderer(const std::string &name) :
		RenderingComponent3D(name),
		_layout(MeshVertexLayout::texture3D())
	{
	}

	void Renderer::bind(TextureMesh3D mesh)
	{
		MeshBuffer layout(MeshVertexLayout::texture3D());
		if (!mesh.empty())
		{
			layout.vertexBuffer().bind(mesh.vertexBuffer());
			layout.indexBuffer().bind(mesh.indexBuffer());
		}
		_mesh = std::move(mesh);
		_layout = std::move(layout);
	}

	const TextureMesh3D &Renderer::mesh() const noexcept
	{
		return _mesh;
	}

	void Renderer::setColor(RGB color)
	{
		if (!std::isfinite(color.r) || !std::isfinite(color.g) || !std::isfinite(color.b) || color.r < 0 || color.g < 0 || color.b < 0)
		{
			throw std::invalid_argument("Primitive3D requires finite nonnegative color channels");
		}
		_color = color;
	}

	const RGB &Renderer::color() const noexcept
	{
		return _color;
	}

	void Renderer::buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context)
	{
		if (owner() == nullptr || _mesh.empty() || !canContribute() || !context.isLayerMaskCompatible(effectiveLayerMask()))
		{
			return;
		}
		const Light::Selection emptySelection;
		const auto &selection = context.lightSelection ? *context.lightSelection : emptySelection;
		const auto lighting = std::make_shared<const Lighting::System>(selection, context.ambientRGB, context.lightChannel, context.captureOrdinal);
		builder.renderPass(EngineView::OpaquePassKey).emplace<DrawCommand>(_mesh, _layout, owner()->transform().modelMatrix(), context.viewProjectionMatrix, _color, lighting);
	}

	BoxRenderer::BoxRenderer(const std::string &name) :
		Renderer(name)
	{
		setGeometry({}, {1, 1, 1});
	}

	void BoxRenderer::setGeometry(const Vector3 &center, const Vector3 &size)
	{
		bind(boxMesh(center, size));
	}

	CubeRenderer::CubeRenderer(const std::string &name) :
		Renderer(name)
	{
		setGeometry({}, 1.0f);
	}

	void CubeRenderer::setGeometry(const Vector3 &center, float side)
	{
		bind(cubeMesh(center, side));
	}

	SphereRenderer::SphereRenderer(const std::string &name) :
		Renderer(name)
	{
		setGeometry({}, 0.5f);
	}

	void SphereRenderer::setGeometry(const Vector3 &center, float radius)
	{
		bind(sphereMesh(center, radius));
	}

	CapsuleRenderer::CapsuleRenderer(const std::string &name) :
		Renderer(name)
	{
		setGeometry({}, 0.5f, 0.5f);
	}

	void CapsuleRenderer::setGeometry(const Vector3 &center, float radius, float halfSegmentLength)
	{
		bind(capsuleMesh(center, radius, halfSegmentLength));
	}

	CylinderRenderer::CylinderRenderer(const std::string &name) :
		Renderer(name)
	{
		setGeometry({}, 0.5f, 1.0f);
	}

	void CylinderRenderer::setGeometry(const Vector3 &center, float radius, float height)
	{
		bind(cylinderMesh(center, radius, height));
	}

	ConeRenderer::ConeRenderer(const std::string &name) :
		Renderer(name)
	{
		setGeometry({}, 0.5f, 1.0f);
	}

	void ConeRenderer::setGeometry(const Vector3 &center, float radius, float height)
	{
		bind(coneMesh(center, radius, height));
	}

	PyramidRenderer::PyramidRenderer(const std::string &name) :
		Renderer(name)
	{
		setGeometry({}, {1, 1, 1});
	}

	void PyramidRenderer::setGeometry(const Vector3 &center, const Vector3 &size)
	{
		bind(pyramidMesh(center, size));
	}
}
