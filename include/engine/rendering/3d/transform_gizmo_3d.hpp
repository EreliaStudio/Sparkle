#pragma once

#include "engine/rendering/3d/line_renderer_3d.hpp"

namespace spk
{
	// Non-interactive transform visualization. The three rings and axes are
	// local to the entity unless an explicit world-space pivot is supplied.
	class TransformGizmo3D : public LineRenderer3D
	{
	public:
		explicit TransformGizmo3D(const std::string &name = "Transform gizmo 3D");

		void setRadius(float radius);
		// The rotation vector is axis times angle in radians, not Euler angles.
		void setRotationPreview(const Vector3 &rotation);
		[[nodiscard]] static std::vector<Geometry> geometry(float radius, const Vector3 &rotation = {}, const Vector3 &pivot = {});

	private:
		float _radius = 1;
		Vector3 _rotation{};
	};
}
