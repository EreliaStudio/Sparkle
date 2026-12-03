#pragma once

#include <vector>

#include "collision/shape_cast.hpp"
#include "geometry/mesh_3d.hpp"
#include "graphics/color.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "rendering/engine/rendering_component.hpp"

namespace spk
{
	// Optional world-space wireframe preview of a production shape cast.
	// Does not query the engine or modify collider state.
	class ShapeCastRenderer : public RenderingComponent3D
	{
	private:
		struct Batch
		{
			Mesh3D mesh;
			MeshBuffer layout;
			RGB color;
		};
		std::vector<Batch> _batches;

	public:
		explicit ShapeCastRenderer(const std::string &name = "Shape cast renderer");

		// Blue: start; gray: requested destination; red: contact; green: accepted
		// reference-point trajectory; yellow: contact normal; orange: unresolved.
		void bind(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Point &displacement, const ShapeCasting::Result &result);
		// Renders the initial, requested and first-contact poses of a continuous rigid motion.
		void bindMotion(const CollisionGeometry::Shape &shape, const Matrix4x4 &transform, const ShapeCasting::Motion &motion, const ShapeCasting::Result &result);
		void clear() noexcept;
		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override;
	};
}
