#include "primitive3d/mesh.hpp"

#include <array>
#include <cmath>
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

		void triangle(TextureMesh3D::Builder &mesh, const Texture3DVertex &a, const Texture3DVertex &b, const Texture3DVertex &c)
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

		[[nodiscard]] Texture3DVertex vertex(const Vector3 &center, const Ring &ring, int segment)
		{
			const float angle = 2 * Pi * static_cast<float>(segment % Segments) / Segments;
			const float x = std::cos(angle);
			const float z = std::sin(angle);
			return {center + Vector3{ring.radius * x, ring.y, ring.radius * z}, {ring.radialNormal * x, ring.verticalNormal, ring.radialNormal * z}, {}};
		}

		void connect(TextureMesh3D::Builder &mesh, const Vector3 &center, const Ring &low, const Ring &high)
		{
			for (int i = 0; i < Segments; ++i)
			{
				const auto a = vertex(center, low, i);
				const auto b = vertex(center, high, i);
				const auto c = vertex(center, high, i + 1);
				const auto d = vertex(center, low, i + 1);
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

		void cap(TextureMesh3D::Builder &mesh, const Vector3 &center, float radius, float y, bool top)
		{
			const float sign = top ? 1.0f : -1.0f;
			const Ring ring{radius, y, 0, sign};
			const Texture3DVertex middle{center + Vector3{0, y, 0}, {0, sign, 0}, {}};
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

		[[nodiscard]] TextureMesh3D capsuleGeometry(const Vector3 &center, float radius, float halfSegmentLength)
		{
			validateCenter(center);
			validateDimension(radius);
			if (!std::isfinite(halfSegmentLength) || halfSegmentLength < 0.0f)
			{
				throw std::invalid_argument("Primitive3D requires a finite nonnegative half segment length");
			}

			std::vector<Ring> rings;
			rings.push_back({0, -halfSegmentLength - radius, 0, -1});
			for (int i = 1; i <= HemisphereRings; ++i)
			{
				const float angle = -Pi * 0.5f + Pi * 0.5f * static_cast<float>(i) / HemisphereRings;
				rings.push_back({radius * std::cos(angle), -halfSegmentLength + radius * std::sin(angle), std::cos(angle), std::sin(angle)});
			}
			for (int i = halfSegmentLength == 0 ? 1 : 0; i < HemisphereRings; ++i)
			{
				const float angle = Pi * 0.5f * static_cast<float>(i) / HemisphereRings;
				rings.push_back({radius * std::cos(angle), halfSegmentLength + radius * std::sin(angle), std::cos(angle), std::sin(angle)});
			}
			rings.push_back({0, halfSegmentLength + radius, 0, 1});

			TextureMesh3D::Builder mesh;
			for (std::size_t i = 1; i < rings.size(); ++i)
			{
				connect(mesh, center, rings[i - 1], rings[i]);
			}
			return std::move(mesh).build();
		}
	}

	TextureMesh3D boxMesh(const Vector3 &center, const Vector3 &size)
	{
		validateCenter(center);
		validateSize(size);
		TextureMesh3D::Builder mesh;
		const auto point = [&](float x, float y, float z) -> Vector3 {
			return center + Vector3{x * size.x * 0.5f, y * size.y * 0.5f, z * size.z * 0.5f};
		};
		const auto face = [&](Vector3 normal, Vector3 a, Vector3 b, Vector3 c, Vector3 d) {
			mesh.addShape({a, normal, {}}, {b, normal, {}}, {c, normal, {}}, {d, normal, {}});
		};
		face({0, 0, 1}, point(-1, 1, 1), point(-1, -1, 1), point(1, -1, 1), point(1, 1, 1));
		face({0, 0, -1}, point(1, 1, -1), point(1, -1, -1), point(-1, -1, -1), point(-1, 1, -1));
		face({1, 0, 0}, point(1, 1, 1), point(1, -1, 1), point(1, -1, -1), point(1, 1, -1));
		face({-1, 0, 0}, point(-1, 1, -1), point(-1, -1, -1), point(-1, -1, 1), point(-1, 1, 1));
		face({0, 1, 0}, point(-1, 1, -1), point(-1, 1, 1), point(1, 1, 1), point(1, 1, -1));
		face({0, -1, 0}, point(-1, -1, 1), point(-1, -1, -1), point(1, -1, -1), point(1, -1, 1));
		return std::move(mesh).build();
	}

	TextureMesh3D cubeMesh(const Vector3 &center, float side)
	{
		return boxMesh(center, {side, side, side});
	}

	TextureMesh3D sphereMesh(const Vector3 &center, float radius)
	{
		return capsuleGeometry(center, radius, 0);
	}

	TextureMesh3D capsuleMesh(const Vector3 &center, float radius, float halfSegmentLength)
	{
		return capsuleGeometry(center, radius, halfSegmentLength);
	}

	TextureMesh3D cylinderMesh(const Vector3 &center, float radius, float height)
	{
		validateCenter(center);
		validateDimension(radius);
		validateDimension(height);
		TextureMesh3D::Builder mesh;
		connect(mesh, center, {radius, -height * 0.5f, 1, 0}, {radius, height * 0.5f, 1, 0});
		cap(mesh, center, radius, -height * 0.5f, false);
		cap(mesh, center, radius, height * 0.5f, true);
		return std::move(mesh).build();
	}

	TextureMesh3D coneMesh(const Vector3 &center, float radius, float height)
	{
		validateCenter(center);
		validateDimension(radius);
		validateDimension(height);
		const double length = std::hypot(static_cast<double>(radius), static_cast<double>(height));
		const float radial = static_cast<float>(height / length);
		const float vertical = static_cast<float>(radius / length);
		TextureMesh3D::Builder mesh;
		connect(mesh, center, {radius, -height * 0.5f, radial, vertical}, {0, height * 0.5f, radial, vertical});
		cap(mesh, center, radius, -height * 0.5f, false);
		return std::move(mesh).build();
	}

	TextureMesh3D pyramidMesh(const Vector3 &center, const Vector3 &size)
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
		TextureMesh3D::Builder mesh;
		const Vector3 bottom{0, -1, 0};
		mesh.addShape({corners[0], bottom, {}}, {corners[1], bottom, {}}, {corners[2], bottom, {}}, {corners[3], bottom, {}});
		for (std::size_t i = 0; i < corners.size(); ++i)
		{
			const auto &a = corners[i];
			const auto &b = corners[(i + 1) % corners.size()];
			const auto normal = (apex - a).cross(b - a).normalized();
			triangle(mesh, {a, normal, {}}, {apex, normal, {}}, {b, normal, {}});
		}
		return std::move(mesh).build();
	}
}
