#pragma once

#include <vector>

#include "engine/rendering/3d/rendering_component.hpp"
#include "core/geometry/mesh_3d.hpp"
#include "gpu/opengl/mesh_buffer.hpp"
#include "core/base/color.hpp"

namespace spk
{
	// Unlit indexed line geometry. Local geometry follows the owning entity.
	// World geometry is independent of the owning entity's transform.
	class LineRenderer3D : public RenderingComponent3D
	{
	public:
		struct Geometry
		{
			Mesh3D mesh;
			RGB color{1, 1, 1};
		};

	protected:
		struct Batch
		{
			Mesh3D mesh;
			MeshBuffer layout;
			RGB color;
		};
		std::vector<Batch> _batches;
		bool _worldSpace = false;

		static void _append(std::vector<Batch> &batches, Mesh3D mesh, RGB color);

	public:
		explicit LineRenderer3D(const std::string &name = "Line renderer 3D");

		void bind(std::vector<Geometry> geometry, bool worldSpace = false);
		void clear() noexcept;
		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override;
	};
}
