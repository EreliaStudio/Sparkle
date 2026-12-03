#include "rendering/engine/shape_cast_renderer.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include "collision/collider.hpp"
#include "graphics/internal/resource.hpp"
#include "graphics/mesh/vertex_layouts.hpp"
#include "graphics/opengl/program.hpp"
#include "graphics/opengl/state.hpp"
#include "graphics/opengl/uniform.hpp"
#include "primitive3d/mesh.hpp"
#include "rendering/render_command.hpp"

namespace spk
{
	namespace
	{
		using Point = ShapeCasting::Point;

		constexpr std::array<RGB, 6> Colors{RGB{0.05f, 0.4f, 1}, RGB{0.35f, 0.5f, 0.65f}, RGB{1, 0.06f, 0.08f}, RGB{1, 0.9f, 0.05f}, RGB{0.1f, 1, 0.2f}, RGB{1, 0.5f, 0.05f}};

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
				static Program program(std::string(resources::text("shaders/shape_cast.vert.glsl")), std::string(resources::text("shaders/ray.frag.glsl")));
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

		Vector3 renderPoint(const Point &point)
		{
			const double limit = (std::numeric_limits<float>::max)();
			for (const auto coordinate : point.data)
			{
				if (!std::isfinite(coordinate) || std::abs(coordinate) > limit)
				{
					throw std::invalid_argument("Shape cast preview point exceeds world coordinate range");
				}
			}
			return Vector3(point);
		}

		void line(Mesh3D::Builder &builder, const Point &a, const Point &b)
		{
			const auto first = builder.addVertex({renderPoint(a), {}});
			const auto second = builder.addVertex({renderPoint(b), {}});
			builder.addIndex(first);
			builder.addIndex(second);
		}

		Point worldPoint(const Matrix4x4 &matrix, const Vector3 &p)
		{
			const Point x{matrix[0][0], matrix[0][1], matrix[0][2]};
			const Point y{matrix[1][0], matrix[1][1], matrix[1][2]};
			const Point z{matrix[2][0], matrix[2][1], matrix[2][2]};
			return x * Point{p.x, p.x, p.x} + y * Point{p.y, p.y, p.y} + z * Point{p.z, p.z, p.z} + Point{matrix[3][0], matrix[3][1], matrix[3][2]};
		}

		Geometry::Mesh previewMesh(const CollisionGeometry::Shape &shape)
		{
			const auto visit = [](const auto &value) -> Geometry::Mesh {
				using T = std::decay_t<decltype(value)>;
				if constexpr (std::is_same_v<T, Geometry::Mesh>)
				{
					return value;
				}
				else
				{
					Mesh3D mesh;
					if constexpr (std::is_same_v<T, CollisionGeometry::Box>)
					{
						mesh = Primitive3D::boxMesh(value.center, value.size);
					}
					else if constexpr (std::is_same_v<T, CollisionGeometry::Sphere>)
					{
						mesh = Primitive3D::sphereMesh(value.center, value.radius);
					}
					else
					{
						mesh = Primitive3D::capsuleMesh(value.center, value.radius, value.halfSegmentLength);
					}
					return Geometry::Mesh::from(mesh, [](const Mesh3DVertex &vertex) {
						return vertex.position;
					});
				}
			};
			return std::visit(visit, shape);
		}

		void outline(Mesh3D::Builder &builder, const Geometry::Mesh &mesh, const Matrix4x4 &transform, const Point &translation)
		{
			const auto vertices = mesh.vertices();
			const auto indices = mesh.indices();
			for (std::size_t i = 0; i < indices.size(); i += 3)
			{
				for (std::size_t edge = 0; edge < 3; ++edge)
				{
					line(builder, worldPoint(transform, vertices[indices[i + edge]]) + translation, worldPoint(transform, vertices[indices[i + (edge + 1) % 3]]) + translation);
				}
			}
		}

		void marker(Mesh3D::Builder &builder, const Point &center)
		{
			for (std::size_t axis = 0; axis < 3; ++axis)
			{
				Point delta{};
				delta.data[axis] = 0.1;
				line(builder, center - delta, center + delta);
			}
		}
	}

	ShapeCastRenderer::ShapeCastRenderer(const std::string &name) :
		RenderingComponent3D(name)
	{
	}

	void ShapeCastRenderer::bind(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const Point &displacement, const ShapeCasting::Result &result)
	{
		const auto bounds = ShapeCasting::bounds(shape, transform);
		(void)ShapeCasting::sweptBounds(bounds, displacement);
		const auto mesh = previewMesh(shape);
		std::array<Mesh3D::Builder, Colors.size()> builders;
		const Point center(bounds.center());
		outline(builders[0], mesh, transform, {});
		outline(builders[1], mesh, transform, displacement);
		line(builders[1], center, center + displacement);
		if (result.hit())
		{
			outline(builders[2], mesh, transform, result.translation);
			line(builders[0], center, center + result.translation);
			if (result.witness)
			{
				marker(builders[3], result.witness->moving);
				marker(builders[3], result.witness->obstacle);
				if (result.normal)
				{
					line(builders[4], result.witness->obstacle, result.witness->obstacle + *result.normal * Point{0.7, 0.7, 0.7});
				}
			}
		}
		else if (result.status == ShapeCasting::Status::Miss)
		{
			line(builders[0], center, center + displacement);
		}
		else
		{
			line(builders[5], center, center + displacement);
		}
		std::vector<Batch> batches;
		for (std::size_t i = 0; i < builders.size(); ++i)
		{
			auto geometry = std::move(builders[i]).build();
			if (!geometry.empty())
			{
				MeshBuffer layout(MeshVertexLayout::mesh3D());
				layout.vertexBuffer().bind(geometry.vertexBuffer());
				layout.indexBuffer().bind(geometry.indexBuffer());
				batches.push_back({std::move(geometry), std::move(layout), Colors[i]});
			}
		}
		_batches = std::move(batches);
	}

	void ShapeCastRenderer::bindMotion(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result)
	{
		const auto bounds = ShapeCasting::bounds(shape, transform);
		(void)ShapeCasting::motionBounds(bounds, motion);
		const auto mesh = previewMesh(shape);
		auto colors = Colors;
		colors[1] = {0.6f, 0.6f, 0.6f};
		std::array<Mesh3D::Builder, Colors.size()> builders;
		outline(builders[0], mesh, transform, {});
		outline(builders[1], mesh, ShapeCasting::transformAt(transform, motion, 1), {});

		double end = 1;
		if (result.hit())
		{
			end = result.time;
			outline(builders[2], mesh, ShapeCasting::transformAt(transform, motion, end), {});
			if (result.witness)
			{
				marker(builders[3], result.witness->moving);
				marker(builders[3], result.witness->obstacle);
			}
		}

		// Use the bounds center as the distance reference. For a centered pure
		// rotation, use an off-axis vertex so the angular travel is visible.
		Point reference(bounds.center());
		if (motion.translation == Point{} && motion.rotation != Point{})
		{
			double radius = motion.rotation.cross(reference - motion.pivot).length();
			if (radius <= 1e-8)
			{
				for (const auto &vertex : mesh.vertices())
				{
					const Point candidate = worldPoint(transform, vertex);
					const double candidateRadius = motion.rotation.cross(candidate - motion.pivot).length();
					if (candidateRadius > radius)
					{
						reference = candidate;
						radius = candidateRadius;
					}
				}
			}
		}
		const auto referenceTransform = Matrix4x4::translation(renderPoint(reference));
		const auto pathPoint = [&](double time) {
			return worldPoint(ShapeCasting::transformAt(referenceTransform, motion, time), {});
		};
		const std::size_t pathColor = result.hit() || result.status == ShapeCasting::Status::Miss ? 4u : 5u;
		constexpr int Segments = 32;
		for (int i = 0; i < Segments; ++i)
		{
			line(builders[pathColor], pathPoint(end * i / Segments), pathPoint(end * (i + 1) / Segments));
		}
		std::vector<Batch> batches;
		for (std::size_t i = 0; i < builders.size(); ++i)
		{
			auto geometry = std::move(builders[i]).build();
			if (!geometry.empty())
			{
				MeshBuffer layout(MeshVertexLayout::mesh3D());
				layout.vertexBuffer().bind(geometry.vertexBuffer());
				layout.indexBuffer().bind(geometry.indexBuffer());
				batches.push_back({std::move(geometry), std::move(layout), colors[i]});
			}
		}
		_batches = std::move(batches);
	}

	void ShapeCastRenderer::bind(const Collider &collider, const Point &displacement, const ShapeCasting::Result &result)
	{
		std::vector<Collider::ContactShape> shapes;
		collider._collectContactShapes(shapes);
		std::vector<Batch> batches;
		for (const auto &part : shapes)
		{
			if (part.shape)
			{
				bind(*part.shape, part.transform, displacement, result);
				for (auto &batch : _batches)
				{
					batches.push_back(std::move(batch));
				}
			}
		}
		_batches = std::move(batches);
	}

	void ShapeCastRenderer::bindMotion(const Collider &collider, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result)
	{
		std::vector<Collider::ContactShape> shapes;
		collider._collectContactShapes(shapes);
		std::vector<Batch> batches;
		for (const auto &part : shapes)
		{
			if (part.shape)
			{
				bindMotion(*part.shape, part.transform, motion, result);
				for (auto &batch : _batches)
				{
					batches.push_back(std::move(batch));
				}
			}
		}
		_batches = std::move(batches);
	}

	void ShapeCastRenderer::clear() noexcept
	{
		_batches.clear();
	}

	void ShapeCastRenderer::buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context)
	{
		if (owner() == nullptr || !canContribute() || !context.isLayerMaskCompatible(effectiveLayerMask()))
		{
			return;
		}
		for (const auto &batch : _batches)
		{
			builder.renderPass(EngineView::OpaquePassKey).emplace<LineDrawCommand>(batch.mesh, batch.layout, context.viewProjectionMatrix, batch.color);
		}
	}
}
