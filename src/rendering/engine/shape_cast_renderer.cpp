#include "rendering/engine/shape_cast_renderer.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include "collision/collider.hpp"
#include "primitive3d/mesh.hpp"

namespace spk
{
	namespace
	{
		using Point = ShapeCasting::Point;

		constexpr std::array<RGB, 6> Colors{RGB{0.6f, 0.6f, 0.6f}, RGB{0.05f, 0.4f, 1}, RGB{1, 0.06f, 0.08f}, RGB{1, 0.9f, 0.05f}, RGB{1, 0.5f, 0.05f}, RGB{0.12f, 0.84f, 0.24f}};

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
	}

	ShapeCastRenderer::ShapeCastRenderer(const std::string &name) :
		LineRenderer3D(name)
	{
		_worldSpace = true;
	}

	void ShapeCastRenderer::bind(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const Point &displacement, const ShapeCasting::Result &result)
	{
		bindMotion(shape, transform, ShapeCasting::Motion{.translation = displacement}, result);
	}

	void ShapeCastRenderer::bindMotion(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result)
	{
		_bindMotion(shape, transform, motion, result);
	}

	void ShapeCastRenderer::_bindMotion(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result, std::vector<LineRenderer3D::Geometry> *requestedGeometry)
	{
		const auto bounds = ShapeCasting::bounds(shape, transform);
		(void)ShapeCasting::motionBounds(bounds, motion);
		const auto mesh = previewMesh(shape);
		std::array<Mesh3D::Builder, Colors.size()> builders;
		// Keep the requested pose visible even when the path is obstructed.
		outline(builders[0], mesh, ShapeCasting::transformAt(transform, motion, 1), {});
		outline(builders[1], mesh, transform, {});
		if (!result.hit() && result.status != ShapeCasting::Status::Miss)
		{
			outline(builders[4], mesh, ShapeCasting::transformAt(transform, motion, result.time), {});
		}
		if (result.hit())
		{
			const std::size_t resolved = result.status == ShapeCasting::Status::InitialOverlap ? 2u : 5u;
			outline(builders[resolved], mesh, ShapeCasting::transformAt(transform, motion, result.time), {});
			if (result.witness && result.normal)
			{
				const Point origin = result.witness->obstacle;
				const Point tip = origin + *result.normal * Point{0.7, 0.7, 0.7};
				line(builders[3], origin, tip);
				const Point axis = std::abs(result.normal->y) < 0.9 ? Point{0, 1, 0} : Point{1, 0, 0};
				const Point cross = result.normal->cross(axis);
				const double length = cross.length();
				if (length > 0)
				{
					const Point side = cross * Point{0.1 / length, 0.1 / length, 0.1 / length};
					const Point back = tip - *result.normal * Point{0.18, 0.18, 0.18};
					line(builders[3], tip, back + side);
					line(builders[3], tip, back - side);
				}
			}
		}

		std::vector<Batch> batches;
		for (std::size_t i = 0; i < builders.size(); ++i)
		{
			auto geometry = std::move(builders[i]).build();
			if (i == 0 && requestedGeometry != nullptr)
			{
				requestedGeometry->push_back({std::move(geometry), Colors[i]});
			}
			else
			{
				_append(batches, std::move(geometry), Colors[i]);
			}
		}
		_batches = std::move(batches);
	}

	void ShapeCastRenderer::bindMotion(const Collider &collider, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result, LineRenderer3D *requestedPose)
	{
		std::vector<Collider::ContactShape> shapes;
		collider._collectContactShapes(shapes);
		std::vector<Batch> batches;
		std::vector<LineRenderer3D::Geometry> requestedGeometry;
		bool drewNormal = false;
		for (const auto &part : shapes)
		{
			if (!part.shape)
			{
				continue;
			}
			auto partResult = result;
			if (drewNormal)
			{
				partResult.normal.reset();
			}
			_bindMotion(*part.shape, part.transform, motion, partResult, requestedPose != nullptr ? &requestedGeometry : nullptr);
			drewNormal = true;
			for (auto &batch : _batches)
			{
				batches.push_back(std::move(batch));
			}
		}
		if (requestedPose != nullptr)
		{
			requestedPose->bind(std::move(requestedGeometry), true);
		}
		_batches = std::move(batches);
	}

}
