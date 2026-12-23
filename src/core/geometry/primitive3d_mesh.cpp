#include "core/geometry/primitive3d_mesh.hpp"
#include "core/geometry/primitive_mesh.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

namespace spk::Primitive3D
{
	namespace
	{
		constexpr int Segments = 32;
		constexpr int HemisphereRings = 8;
		constexpr float Pi = std::numbers::pi_v<float>;

		void validateCenter(const Vector3 &center)
		{
			if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z))
			{
				throw std::invalid_argument("Primitive3D requires a finite center");
			}
		}

		void validateDimension(float value)
		{
			if (!std::isfinite(value) || value <= 0.0f)
			{
				throw std::invalid_argument("Primitive3D requires finite positive dimensions");
			}
		}

		void validateSize(const Vector3 &size)
		{
			validateDimension(size.x);
			validateDimension(size.y);
			validateDimension(size.z);
		}

		void triangle(Mesh3D::Builder &mesh, const Mesh3DVertex &a, const Mesh3DVertex &b, const Mesh3DVertex &c)
		{
			const auto first = mesh.addVertex(a);
			const auto second = mesh.addVertex(b);
			const auto third = mesh.addVertex(c);
			mesh.addTriangle(first, second, third);
		}

		struct Ring
		{
			float radius;
			float y;
			float radialNormal;
			float verticalNormal;
		};

		[[nodiscard]] Mesh3DVertex vertex(const Vector3 &center, const Ring &ring, int segment, int segments = Segments)
		{
			const int index = segment % segments;
			const float angle = 2 * Pi * static_cast<float>(index) / segments;
			float x = std::cos(angle);
			float z = std::sin(angle);
			// Preserve exact axis vertices instead of allowing trigonometric
			// roundoff to separate two meshes that meet at a cardinal point.
			if (index == 0)
			{
				x = 1;
				z = 0;
			}
			else if (segments % 2 == 0 && index == segments / 2)
			{
				x = -1;
				z = 0;
			}
			else if (segments % 4 == 0 && index == segments / 4)
			{
				x = 0;
				z = 1;
			}
			else if (segments % 4 == 0 && index == segments - segments / 4)
			{
				x = 0;
				z = -1;
			}
			return {center + Vector3{ring.radius * x, ring.y, ring.radius * z}, {ring.radialNormal * x, ring.verticalNormal, ring.radialNormal * z}};
		}

		void connect(Mesh3D::Builder &mesh, const Vector3 &center, const Ring &low, const Ring &high, int segments = Segments)
		{
			for (int i = 0; i < segments; ++i)
			{
				const auto a = vertex(center, low, i, segments);
				const auto b = vertex(center, high, i, segments);
				const auto c = vertex(center, high, i + 1, segments);
				const auto d = vertex(center, low, i + 1, segments);
				if (high.radius != 0.0f)
				{
					triangle(mesh, a, b, c);
				}
				if (low.radius != 0.0f)
				{
					triangle(mesh, a, c, d);
				}
			}
		}

		void cap(Mesh3D::Builder &mesh, const Vector3 &center, float radius, float y, bool top)
		{
			const float sign = top ? 1.0f : -1.0f;
			const Ring ring{radius, y, 0, sign};
			const Mesh3DVertex middle{center + Vector3{0, y, 0}, {0, sign, 0}};
			for (int i = 0; i < Segments; ++i)
			{
				const auto a = vertex(center, ring, i);
				const auto b = vertex(center, ring, i + 1);
				if (top)
				{
					triangle(mesh, middle, b, a);
				}
				else
				{
					triangle(mesh, middle, a, b);
				}
			}
		}

		[[nodiscard]] Mesh3D capsuleGeometry(const Vector3 &center, float radius, float halfSegmentLength, int segments = Segments, int hemisphereRings = HemisphereRings)
		{
			validateCenter(center);
			validateDimension(radius);
			if (!std::isfinite(halfSegmentLength) || halfSegmentLength < 0.0f)
			{
				throw std::invalid_argument("Primitive3D requires a finite nonnegative half segment length");
			}

			if (segments < 3 || hemisphereRings < 1)
			{
				throw std::invalid_argument("Primitive3D requires at least three segments and one hemisphere ring");
			}
			// The render mesh uses three vertices per triangle. Check before allocating.
			const auto vertexCount = 12ULL * static_cast<std::uint64_t>(hemisphereRings);
			if (vertexCount > (std::numeric_limits<Mesh3D::Index>::max)() / static_cast<std::uint64_t>(segments))
			{
				throw std::overflow_error("Primitive3D tessellation exceeds the mesh index range");
			}

			std::vector<Ring> rings;
			rings.push_back({0, -halfSegmentLength - radius, 0, -1});
			for (int i = 1; i <= hemisphereRings; ++i)
			{
				const float angle = i == hemisphereRings ? 0.0f : -Pi * 0.5f + Pi * 0.5f * static_cast<float>(i) / hemisphereRings;
				rings.push_back({radius * std::cos(angle), -halfSegmentLength + radius * std::sin(angle), std::cos(angle), std::sin(angle)});
			}
			for (int i = halfSegmentLength == 0 ? 1 : 0; i < hemisphereRings; ++i)
			{
				const float angle = Pi * 0.5f * static_cast<float>(i) / hemisphereRings;
				rings.push_back({radius * std::cos(angle), halfSegmentLength + radius * std::sin(angle), std::cos(angle), std::sin(angle)});
			}
			rings.push_back({0, halfSegmentLength + radius, 0, 1});

			Mesh3D::Builder mesh;
			for (std::size_t i = 1; i < rings.size(); ++i)
			{
				connect(mesh, center, rings[i - 1], rings[i], segments);
			}
			return std::move(mesh).build();
		}
	}

	Mesh3D boxMesh(const Vector3 &center, const Vector3 &size)
	{
		validateCenter(center);
		validateSize(size);
		Mesh3D::Builder mesh;
		const auto point = [&](float x, float y, float z) -> Vector3 {
			return center + Vector3{x * size.x * 0.5f, y * size.y * 0.5f, z * size.z * 0.5f};
		};
		const auto face = [&](Vector3 normal, Vector3 a, Vector3 b, Vector3 c, Vector3 d) {
			mesh.addShape({a, normal}, {b, normal}, {c, normal}, {d, normal});
		};
		face({0, 0, 1}, point(-1, 1, 1), point(-1, -1, 1), point(1, -1, 1), point(1, 1, 1));
		face({0, 0, -1}, point(1, 1, -1), point(1, -1, -1), point(-1, -1, -1), point(-1, 1, -1));
		face({1, 0, 0}, point(1, 1, 1), point(1, -1, 1), point(1, -1, -1), point(1, 1, -1));
		face({-1, 0, 0}, point(-1, 1, -1), point(-1, -1, -1), point(-1, -1, 1), point(-1, 1, 1));
		face({0, 1, 0}, point(-1, 1, -1), point(-1, 1, 1), point(1, 1, 1), point(1, 1, -1));
		face({0, -1, 0}, point(-1, -1, 1), point(-1, -1, -1), point(1, -1, -1), point(1, -1, 1));
		return std::move(mesh).build();
	}

	Mesh3D cubeMesh(const Vector3 &center, float side)
	{
		return boxMesh(center, {side, side, side});
	}

	Mesh3D sphereMesh(const Vector3 &center, float radius)
	{
		return capsuleGeometry(center, radius, 0);
	}

	Mesh3D capsuleMesh(const Vector3 &center, float radius, float halfSegmentLength)
	{
		return capsuleGeometry(center, radius, halfSegmentLength);
	}

	Mesh3D sphereMesh(const Vector3 &center, float radius, int segments, int hemisphereRings)
	{
		return capsuleGeometry(center, radius, 0, segments, hemisphereRings);
	}

	Mesh3D capsuleMesh(const Vector3 &center, float radius, float halfSegmentLength, int segments, int hemisphereRings)
	{
		return capsuleGeometry(center, radius, halfSegmentLength, segments, hemisphereRings);
	}

	Mesh3D cylinderMesh(const Vector3 &center, float radius, float height)
	{
		validateCenter(center);
		validateDimension(radius);
		validateDimension(height);
		Mesh3D::Builder mesh;
		connect(mesh, center, {radius, -height * 0.5f, 1, 0}, {radius, height * 0.5f, 1, 0});
		cap(mesh, center, radius, -height * 0.5f, false);
		cap(mesh, center, radius, height * 0.5f, true);
		return std::move(mesh).build();
	}

	Mesh3D coneMesh(const Vector3 &center, float radius, float height)
	{
		validateCenter(center);
		validateDimension(radius);
		validateDimension(height);
		const double length = std::hypot(static_cast<double>(radius), static_cast<double>(height));
		const float radial = static_cast<float>(height / length);
		const float vertical = static_cast<float>(radius / length);
		Mesh3D::Builder mesh;
		connect(mesh, center, {radius, -height * 0.5f, radial, vertical}, {0, height * 0.5f, radial, vertical});
		cap(mesh, center, radius, -height * 0.5f, false);
		return std::move(mesh).build();
	}

	Mesh3D pyramidMesh(const Vector3 &center, const Vector3 &size)
	{
		validateCenter(center);
		validateSize(size);
		const Vector3 half{size.x * 0.5f, size.y * 0.5f, size.z * 0.5f};
		const std::array<Vector3, 4> corners{
			center + Vector3{-half.x, -half.y, -half.z},
			center + Vector3{half.x, -half.y, -half.z},
			center + Vector3{half.x, -half.y, half.z},
			center + Vector3{-half.x, -half.y, half.z}};
		const auto apex = center + Vector3{0, half.y, 0};
		Mesh3D::Builder mesh;
		const Vector3 bottom{0, -1, 0};
		mesh.addShape({corners[0], bottom}, {corners[1], bottom}, {corners[2], bottom}, {corners[3], bottom});
		for (std::size_t i = 0; i < corners.size(); ++i)
		{
			const auto &a = corners[i];
			const auto &b = corners[(i + 1) % corners.size()];
			const auto normal = (apex - a).cross(b - a).normalized();
			triangle(mesh, {a, normal}, {apex, normal}, {b, normal});
		}
		return std::move(mesh).build();
	}
}

namespace spk::Geometry::Primitives
{
	namespace
	{
		Mesh geometryFrom(const Mesh3D &source)
		{
			Mesh::Builder builder;
			std::map<std::array<float, 3>, Mesh::Index> unique;
			std::vector<Mesh::Index> remap;
			const auto vertices = source.vertices();
			remap.reserve(vertices.size());
			for (const auto &vertex : vertices)
			{
				const auto &p = vertex.position;
				if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
				{
					throw std::invalid_argument("Primitive mesh requires finite vertices");
				}
				const std::array<float, 3> key{p.x, p.y, p.z};
				const auto existing = unique.find(key);
				if (existing != unique.end())
				{
					remap.push_back(existing->second);
				}
				else
				{
					const auto index = builder.addVertex(p);
					unique.emplace(key, index);
					remap.push_back(index);
				}
			}
			const auto indices = source.indices();
			for (std::size_t i = 0; i < indices.size(); i += 3)
			{
				const TVector3<double> a(vertices[indices[i]].position);
				const TVector3<double> b(vertices[indices[i + 1]].position);
				const TVector3<double> c(vertices[indices[i + 2]].position);
				if ((b - a).cross(c - a).length() == 0)
				{
					throw std::invalid_argument("Primitive dimensions collapse a triangle at mesh precision");
				}
				builder.addTriangle(remap[indices[i]], remap[indices[i + 1]], remap[indices[i + 2]]);
			}
			return std::move(builder).build();
		}
	}

	Mesh box(const Vector3 &center, const Vector3 &size)
	{
		return geometryFrom(Primitive3D::boxMesh(center, size));
	}

	Mesh cube(const Vector3 &center, float side)
	{
		return geometryFrom(Primitive3D::cubeMesh(center, side));
	}

	Mesh sphere(const Vector3 &center, float radius, int segments, int hemisphereRings)
	{
		return geometryFrom(Primitive3D::sphereMesh(center, radius, segments, hemisphereRings));
	}

	Mesh capsule(const Vector3 &center, float radius, float halfSegmentLength, int segments, int hemisphereRings)
	{
		return geometryFrom(Primitive3D::capsuleMesh(center, radius, halfSegmentLength, segments, hemisphereRings));
	}
}
