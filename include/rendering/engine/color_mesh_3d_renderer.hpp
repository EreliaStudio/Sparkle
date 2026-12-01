#pragma once

#include "geometry/mesh_3d.hpp"
#include "graphics/color.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "rendering/engine/rendering_component.hpp"

namespace spk
{
	class ColorMesh3DRenderer : public RenderingComponent3D
	{
	private:
		Mesh3D _mesh;
		MeshBuffer _layout;
		RGB _color{1, 1, 1};

	public:
		explicit ColorMesh3DRenderer(const std::string &name = "Color mesh 3D renderer");

		void bind(Mesh3D mesh);
		[[nodiscard]] const Mesh3D &mesh() const noexcept;
		void setColor(RGB color);
		[[nodiscard]] const RGB &color() const noexcept;
		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override;
	};

}
