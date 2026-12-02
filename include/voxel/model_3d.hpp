#pragma once

#include <string>

#include "model3d/object.hpp"
#include "rendering/engine/model_3d_renderer.hpp"
#include "voxel/graphics.hpp"

namespace spk::Voxel
{
	class RenderingSystem;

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

	class Model3DGraphics final : public Graphics
	{
	public:
		using ElementType = Model3DElement;
		using RenderingSystem = spk::Voxel::RenderingSystem;

		explicit Model3DGraphics(const ElementType &element);
	};

	using Model3D = spk::Model3D::Object<Model3DGraphics>;
	using Model3DRenderer = spk::Model3DRenderer<Model3DGraphics>;
}
