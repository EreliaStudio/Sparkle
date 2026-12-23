#pragma once

#include "engine/rendering/3d/rendering_component.hpp"
#include "core/geometry/mesh_3d.hpp"
#include "gpu/opengl/mesh_buffer.hpp"
#include "core/base/color.hpp"

namespace spk
{
	class ColorMesh3DGraphics
	{
	private:
		Mesh3D _mesh;
		MeshBuffer _layout;
		RGB _color{1, 1, 1};

	public:
		ColorMesh3DGraphics();

		void bind(Mesh3D mesh);
		[[nodiscard]] const Mesh3D &mesh() const noexcept;
		void setColor(RGB color);
		[[nodiscard]] const RGB &color() const noexcept;
		void buildRenderSnapshot(RenderSnapshot::Builder &builder, const Matrix4x4 &model, const EngineView::CaptureContext &context) const;
	};

	class ColorMesh3DRenderer : public RenderingComponent3D
	{
	private:
		ColorMesh3DGraphics _graphics;

	public:
		explicit ColorMesh3DRenderer(const std::string &name = "Color mesh 3D renderer");
		void bind(Mesh3D mesh);
		[[nodiscard]] const Mesh3D &mesh() const noexcept;
		void setColor(RGB color);
		[[nodiscard]] const RGB &color() const noexcept;
		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override;
	};

}
