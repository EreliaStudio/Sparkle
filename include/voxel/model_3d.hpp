#pragma once

#include <optional>
#include <string>
#include <vector>

#include "graphics/opengl/mesh_buffer.hpp"
#include "graphics/palette.hpp"
#include "model3d/object.hpp"
#include "rendering/engine/model_3d_renderer.hpp"
#include "voxel/geometry.hpp"

namespace spk::Voxel
{
	// A baked voxel part, independent of the current model pose.
	class Model3DElement final : public spk::Model3D::Blueprint::Element
	{
	private:
		Geometry _geometry;
		spk::Palette _palette;

	public:
		Model3DElement(std::string name, Geometry geometry, spk::Palette palette);
		[[nodiscard]] const Geometry &geometry() const noexcept;
		[[nodiscard]] const spk::Palette &palette() const noexcept;
	};

	class Model3DGraphics final
	{
	public:
		using ElementType = Model3DElement;

	private:
		Geometry _geometry;
		spk::Palette _palette;
		std::vector<std::uint32_t> _materialRemap;
		std::optional<MeshBuffer> _opaqueLayout;
		std::optional<MeshBuffer> _transparentLayout;

	public:
		explicit Model3DGraphics(const ElementType &element);
		void buildRenderSnapshot(RenderSnapshot::Builder &builder, const Matrix4x4 &world, const EngineView::CaptureContext &context) const;
	};

	using Model3D = spk::Model3D::Object<Model3DGraphics>;
	using Model3DRenderer = spk::Model3DRenderer<Model3DGraphics>;
}
