#pragma once

#include "geometry/texture_mesh_3d.hpp"
#include "graphics/color.hpp"
#include "graphics/opengl/mesh_buffer.hpp"
#include "rendering/engine/rendering_component.hpp"

namespace spk::Primitive3D
{
	class Renderer : public RenderingComponent3D
	{
	private:
		TextureMesh3D _mesh;
		MeshBuffer _layout;
		RGB _color{1, 1, 1};

	public:
		explicit Renderer(const std::string &name = "Primitive renderer");

		void bind(TextureMesh3D mesh);
		[[nodiscard]] const TextureMesh3D &mesh() const noexcept;
		void setColor(RGB color);
		[[nodiscard]] const RGB &color() const noexcept;
		void buildViewRenderSnapshot(RenderSnapshot::Builder &builder, const EngineView::CaptureContext &context) override;
	};

	class BoxRenderer : public Renderer
	{
	public:
		explicit BoxRenderer(const std::string &name = "Box renderer");
		void setGeometry(const Vector3 &center, const Vector3 &size);
	};

	class CubeRenderer : public Renderer
	{
	public:
		explicit CubeRenderer(const std::string &name = "Cube renderer");
		void setGeometry(const Vector3 &center, float side);
	};

	class SphereRenderer : public Renderer
	{
	public:
		explicit SphereRenderer(const std::string &name = "Sphere renderer");
		void setGeometry(const Vector3 &center, float radius);
	};

	class CapsuleRenderer : public Renderer
	{
	public:
		explicit CapsuleRenderer(const std::string &name = "Capsule renderer");
		void setGeometry(const Vector3 &center, float radius, float halfSegmentLength);
	};

	class CylinderRenderer : public Renderer
	{
	public:
		explicit CylinderRenderer(const std::string &name = "Cylinder renderer");
		void setGeometry(const Vector3 &center, float radius, float height);
	};

	class ConeRenderer : public Renderer
	{
	public:
		explicit ConeRenderer(const std::string &name = "Cone renderer");
		void setGeometry(const Vector3 &center, float radius, float height);
	};

	class PyramidRenderer : public Renderer
	{
	public:
		explicit PyramidRenderer(const std::string &name = "Pyramid renderer");
		void setGeometry(const Vector3 &center, const Vector3 &size);
	};
}
