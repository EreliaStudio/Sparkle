#include "engine/rendering/3d/transform_gizmo_3d.hpp"

#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace spk
{
	namespace
	{
		void line(Mesh3D::Builder &builder, const Vector3 &a, const Vector3 &b)
		{
			builder.addIndex(builder.addVertex({a, {}}));
			builder.addIndex(builder.addVertex({b, {}}));
		}

		Vector3 scale(const Vector3 &v, float amount)
		{
			return v * Vector3{amount, amount, amount};
		}

		Vector3 radial(const Vector3 &u, const Vector3 &v, float angle)
		{
			return scale(u, std::cos(angle)) + scale(v, std::sin(angle));
		}

		void ring(Mesh3D::Builder &builder, const Vector3 &pivot, const Vector3 &u, const Vector3 &v, float radius)
		{
			constexpr int segments = 72;
			constexpr float step = 2 * std::numbers::pi_v<float> / segments;
			for (int i = 0; i < segments; ++i)
			{
				const auto a = radial(u, v, i * step);
				const auto b = radial(u, v, (i + 1) * step);
				line(builder, pivot + scale(a, radius), pivot + scale(b, radius));
				if (i % 3 == 0)
				{
					line(builder, pivot + scale(a, radius), pivot + scale(a, radius * (i % 18 == 0 ? 0.86f : 0.94f)));
				}
			}
		}
	}

	TransformGizmo3D::TransformGizmo3D(const std::string &name) :
		LineRenderer3D(name)
	{
		bind(geometry(_radius));
	}

	void TransformGizmo3D::setRadius(float radius)
	{
		bind(geometry(radius, _rotation));
		_radius = radius;
	}

	void TransformGizmo3D::setRotationPreview(const Vector3 &rotation)
	{
		bind(geometry(_radius, rotation));
		_rotation = rotation;
	}

	std::vector<LineRenderer3D::Geometry> TransformGizmo3D::geometry(float radius, const Vector3 &rotation, const Vector3 &pivot)
	{
		if (!std::isfinite(radius) || radius <= 0 || !std::isfinite(rotation.length()) || !std::isfinite(pivot.length()))
		{
			throw std::invalid_argument("TransformGizmo3D requires a finite positive radius and finite pose");
		}
		constexpr std::array<Vector3, 3> axes{Vector3{1, 0, 0}, Vector3{0, 1, 0}, Vector3{0, 0, 1}};
		constexpr std::array<RGB, 3> colors{RGB{1, 0.2f, 0.2f}, RGB{0.2f, 1, 0.25f}, RGB{0.25f, 0.55f, 1}};
		std::vector<Geometry> result;
		const float angle = static_cast<float>(rotation.length());
		for (std::size_t i = 0; i < axes.size(); ++i)
		{
			Mesh3D::Builder builder;
			const auto &axis = axes[i];
			const auto &u = axes[(i + 1) % 3];
			const auto &v = axes[(i + 2) % 3];
			const auto tip = pivot + scale(axis, radius * 1.2f);
			line(builder, pivot, tip);
			line(builder, tip, tip - scale(axis, radius * 0.15f) + scale(u, radius * 0.06f));
			line(builder, tip, tip - scale(axis, radius * 0.15f) - scale(u, radius * 0.06f));
			ring(builder, pivot, u, v, radius);
			// A local reference marker follows the owner's transform, even
			// when no explicit rotation preview is supplied.
			const auto marker = pivot + scale(u, radius);
			line(builder, marker, marker - scale(u, radius * 0.16f) + scale(v, radius * 0.07f));
			line(builder, marker, marker - scale(u, radius * 0.16f) - scale(v, radius * 0.07f));
			// Only put a preview cursor on a principal ring for a rotation about that axis.
			if (angle > 0 && std::abs(rotation.data[i]) == angle)
			{
				const auto cursor = radial(u, v, rotation.data[i]);
				line(builder, pivot + scale(cursor, radius * 0.65f), pivot + scale(cursor, radius * 1.12f));
			}
			result.push_back({std::move(builder).build(), colors[i]});
		}
		// An oblique axis-angle motion is not three independent Euler rotations.
		// Show its actual plane and angle on a separate yellow ring.
		if (angle > 0 && std::abs(rotation.x) != angle && std::abs(rotation.y) != angle && std::abs(rotation.z) != angle)
		{
			const auto axis = scale(rotation, 1 / angle);
			auto u = axis.cross(std::abs(axis.x) < 0.9f ? axes[0] : axes[1]);
			u = scale(u, 1 / static_cast<float>(u.length()));
			const auto v = axis.cross(u);
			Mesh3D::Builder builder;
			ring(builder, pivot, u, v, radius * 1.12f);
			const auto cursor = radial(u, v, angle);
			line(builder, pivot + scale(cursor, radius * 0.7f), pivot + scale(cursor, radius * 1.24f));
			result.push_back({std::move(builder).build(), {1, 0.85f, 0.15f}});
		}
		return result;
	}
}
