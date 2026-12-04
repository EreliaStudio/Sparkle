#pragma once

#include <vector>

#include "collision/shape_cast.hpp"
#include "geometry/mesh_3d.hpp"
#include "graphics/color.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "rendering/engine/line_renderer_3d.hpp"

namespace spk
{
	class Collider;

	// Optional world-space wireframe preview of a production shape cast.
	// Does not query the engine or modify collider state.
	class ShapeCastRenderer : public LineRenderer3D
	{
	private:
		void _bindMotion(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result, std::vector<LineRenderer3D::Geometry> *requestedGeometry = nullptr);

	public:
		explicit ShapeCastRenderer(const std::string &name = "Shape cast renderer");

		// Blue: initial pose; gray: requested destination; green: contact; red: penetration.
		// Yellow: contact normal, if available. Orange: unresolved destination.
		// No trajectory is drawn: all previews show poses, not paths.
		void bind(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const ShapeCasting::Result &result);
		// Renders the initial, requested and (when available) first contact poses.
		void bindMotion(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result);
		// Optionally draw the requested pose on a separate entity's line renderer.
		// The initial and resolved poses stay on this renderer.
		void bindMotion(const Collider &collider, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result, LineRenderer3D *requestedPose = nullptr);
	};
}
